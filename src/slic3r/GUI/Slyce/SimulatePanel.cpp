// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "SimulatePanel.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <utility>
#include <vector>

#include <wx/brush.h>
#include <wx/control.h>
#include <wx/cursor.h>
#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>
#include <wx/event.h>
#include <wx/font.h>
#include <wx/graphics.h>
#include <wx/numformatter.h>
#include <wx/pen.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/wupdlock.h>

#include "libslic3r/Config.hpp"
#include "libslic3r/PresetBundle.hpp"
#include "slic3r/GUI/GUI.hpp"
#include "slic3r/GUI/GUI_App.hpp"
#include "slic3r/GUI/I18N.hpp"
#include "slic3r/GUI/MainFrame.hpp"
#include "slic3r/GUI/Widgets/Button.hpp"
#include "slic3r/GUI/Widgets/ComboBox.hpp"
#include "slic3r/GUI/Widgets/Label.hpp"
#include "slic3r/GUI/Widgets/StateColor.hpp"
#include "slic3r/GUI/format.hpp"
#include "Theme.hpp"

namespace Slic3r { namespace GUI { namespace Slyce {

namespace {

constexpr double PI = 3.14159265358979323846;

// Colours of Simulate.dc.html beyond Theme.hpp. None is on Orca's dark-mode map (StateColor.cpp), so
// UpdateDarkUI leaves the windows that carry them alone; #2C2C2E is on it, hence outline() one step off.
wxColour section()     { return wxColour(25, 25, 26); }    // #19191A
wxColour track()       { return wxColour(17, 17, 18); }    // #111112
wxColour border()      { return wxColour(38, 38, 40); }    // rgba(255,255,255,.08) over the panel
wxColour outline()     { return wxColour(45, 45, 47); }    // #2C2C2E
wxColour soft2()       { return wxColour(142, 142, 147); } // #8E8E93
wxColour muted()       { return wxColour(110, 110, 115); } // #6E6E73
wxColour disabled()    { return wxColour(72, 72, 76); }
wxColour red()         { return wxColour(255, 107, 97); }  // #FF6B61, failures
wxColour red_strong()  { return wxColour(255, 69, 58); }   // #FF453A
wxColour red_text()    { return wxColour(229, 199, 196); } // #E5C7C4
wxColour blue()        { return wxColour(100, 168, 255); } // #64A8FF, notices and ratings
wxColour blue_label()  { return wxColour(143, 184, 232); } // #8FB8E8
wxColour blue_bg()     { return wxColour(15, 34, 60); }    // rgba(10,38,74,.7) over a section
wxColour blue_border() { return wxColour(19, 68, 118); }   // rgba(10,132,255,.4) over a section

constexpr int COLUMN_W = 330; // DIP, width of the side panels
constexpr int WRAP_W   = 262; // DIP, width of wrapped notes inside a section

wxFont font(const wxFont& f) { return Theme::ui_font(f); }

// A number for the UI: locale decimal separator, no trailing zeros.
wxString num(double v, int decimals = 1)
{
    return wxNumberFormatter::ToString(v, decimals, wxNumberFormatter::Style_NoTrailingZeroes);
}

// TRN A pressure in pounds per square inch, e.g. "52 psi".
wxString psi(double v) { return format_wxstr(_L("%1% psi"), num(v)); }

wxStaticText* add_text(wxWindow* parent, const wxString& s, const wxFont& f, const wxColour& fg)
{
    auto* t = new wxStaticText(parent, wxID_ANY, s);
    t->SetFont(font(f));
    t->SetForegroundColour(fg);
    t->SetBackgroundColour(parent->GetBackgroundColour());
    return t;
}

wxStaticText* add_note(wxWindow* parent, const wxString& s, const wxColour& fg = muted())
{
    wxStaticText* t = add_text(parent, s, Label::Body_12, fg);
    t->Wrap(parent->FromDIP(WRAP_W));
    return t;
}

// The white primary button and the outlined secondary one of the mockup, as Orca Buttons.
::Button* add_button(wxWindow* parent, const wxString& label, bool primary)
{
    auto* b = new ::Button(parent, label);
    b->SetFont(font(Label::Head_14));
    b->SetCornerRadius(b->FromDIP(12));
    const wxColour dim(58, 58, 60), dim_text(120, 120, 125);
    if (primary) {
        const StateColor fill(std::pair(dim, int(StateColor::Disabled)), std::pair(wxColour(224, 224, 226), int(StateColor::Hovered)),
                              std::pair(Theme::text(), int(StateColor::Normal)));
        b->SetBackgroundColor(fill);
        b->SetBorderColor(fill);
        b->SetTextColor(StateColor(std::pair(dim_text, int(StateColor::Disabled)), std::pair(Theme::bg(), int(StateColor::Normal))));
    } else {
        b->SetBackgroundColor(StateColor(std::pair(Theme::surface(), int(StateColor::Disabled)), std::pair(Theme::hover(), int(StateColor::Hovered)),
                                         std::pair(Theme::surface(), int(StateColor::Normal))));
        b->SetBorderColor(StateColor(std::pair(outline(), int(StateColor::Disabled)), std::pair(dim, int(StateColor::Normal))));
        b->SetTextColor(StateColor(std::pair(dim_text, int(StateColor::Disabled)), std::pair(Theme::text(), int(StateColor::Normal))));
    }
    b->SetMinSize(wxSize(b->FromDIP(90), b->FromDIP(44)));
    return b;
}

// Disabled until the solver exists (decision 0004); the reason shows as a tooltip, also on Windows where a
// disabled window gets no mouse events.
void not_yet(::Button* b)
{
    b->Enable(false);
    b->SetToolTip(_L("Not available yet: the simulation solver is not built."));
    b->EnableTooltipEvenDisabled();
}

// The lower half of an ellipse as line segments, from its left end to its right end or back.
void lower_half(wxGraphicsPath& p, double cx, double cy, double rx, double ry, bool left_to_right, bool move_first, double fraction = 1.)
{
    constexpr int N = 32;
    const int     n = std::max(1, int(std::round(N * std::clamp(fraction, 0., 1.))));
    for (int i = 0; i <= n; ++i) {
        const double a   = PI * i / N;
        const double ang = left_to_right ? PI - a : a;
        const double x = cx + rx * std::cos(ang), y = cy + ry * std::sin(ang);
        if (i == 0 && move_first)
            p.MoveToPoint(x, y);
        else
            p.AddLineToPoint(x, y);
    }
}

// Piecewise-linear keyframes, as the mockup's CSS animations.
double keyframes(double t, std::initializer_list<std::pair<double, double>> keys)
{
    const auto* prev = keys.begin();
    if (t <= prev->first)
        return prev->second;
    for (const auto* k = keys.begin() + 1; k != keys.end(); prev = k, ++k)
        if (t <= k->first)
            return prev->second + (k->second - prev->second) * (t - prev->first) / std::max(1e-9, k->first - prev->first);
    return prev->second;
}

double ease_out(double t) { return 1. - (1. - t) * (1. - t); }

} // namespace

namespace sim {

// ---- Painted pieces in the Slyce look ----

// A rounded block: the side panels, the playback bar and the sections inside them. Its background colour is
// its fill, so text and Orca widgets placed on it take the right colour around their corners.
class Card : public wxPanel
{
public:
    Card(wxWindow* parent, const wxColour& fill, int radius_dip, const wxColour& edge = wxNullColour)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL | wxBORDER_NONE)
        , m_fill(fill), m_edge(edge), m_radius(radius_dip)
    {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        SetBackgroundColour(fill);
        Bind(wxEVT_PAINT, &Card::on_paint, this);
        Bind(wxEVT_SIZE, [this](wxSizeEvent& e) { Refresh(); e.Skip(); });
    }

private:
    void on_paint(wxPaintEvent&)
    {
        wxAutoBufferedPaintDC dc(this);
        dc.SetBackground(wxBrush(GetParent()->GetBackgroundColour()));
        dc.Clear();
        wxGCDC gdc(dc);
        gdc.SetPen(m_edge.IsOk() ? wxPen(m_edge, 1) : *wxTRANSPARENT_PEN);
        gdc.SetBrush(wxBrush(m_fill));
        const wxSize sz = GetClientSize();
        gdc.DrawRoundedRectangle(0, 0, sz.x, sz.y, FromDIP(m_radius));
    }

    wxColour m_fill, m_edge;
    int      m_radius;
};

// A grid of choices: outlined buttons (the test picker) or a segmented control, dark or with a white
// selection (playback speed). A disabled chip shows its tooltip and cannot be picked.
class Chips : public wxPanel
{
public:
    enum class Style { Outline, Segment, SegmentLight };
    struct Chip { wxString label; bool enabled { true }; wxString tip; };

    Chips(wxWindow* parent, std::vector<Chip> chips, int cols, Style style, int selected, std::function<void(int)> on_pick)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE)
        , m_chips(std::move(chips)), m_cols(std::max(1, cols)), m_style(style), m_selected(selected), m_on_pick(std::move(on_pick))
    {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        Bind(wxEVT_PAINT, &Chips::on_paint, this);
        Bind(wxEVT_SIZE, [this](wxSizeEvent& e) { Refresh(); e.Skip(); });
        Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& e) {
            const int i = hit(e.GetPosition());
            if (i >= 0 && m_chips[i].enabled && i != m_selected) {
                m_selected = i;
                Refresh();
                if (m_on_pick)
                    m_on_pick(i);
            }
            e.Skip();
        });
        Bind(wxEVT_MOTION, [this](wxMouseEvent& e) { set_hover(hit(e.GetPosition())); e.Skip(); });
        Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent& e) { set_hover(-1); e.Skip(); });

        int tw = 0;
        for (const Chip& c : m_chips) {
            int w = 0, h = 0;
            GetTextExtent(c.label, &w, &h, nullptr, nullptr, &label_font(true));
            tw = std::max(tw, w);
        }
        SetMinSize(wxSize(m_cols * (tw + FromDIP(16)) + (m_cols - 1) * gap() + 2 * pad(), 2 * pad() + rows() * chip_h() + (rows() - 1) * gap()));
    }

private:
    int rows() const { return (int(m_chips.size()) + m_cols - 1) / m_cols; }
    int pad() const { return m_style == Style::Outline ? 0 : FromDIP(3); }
    int gap() const { return m_style == Style::Outline ? FromDIP(6) : FromDIP(3); }
    int chip_h() const { return FromDIP(m_style == Style::Outline ? 34 : 30); }
    const wxFont& label_font(bool selected) const
    {
        static wxFont head, body;
        head = font(m_style == Style::Segment ? Label::Head_13 : Label::Head_12);
        body = font(m_style == Style::Segment ? Label::Body_13 : Label::Body_12);
        return selected ? head : body;
    }
    wxRect cell(int i) const
    {
        const int w = (GetClientSize().x - 2 * pad() - (m_cols - 1) * gap()) / m_cols;
        return wxRect(pad() + (i % m_cols) * (w + gap()), pad() + (i / m_cols) * (chip_h() + gap()), w, chip_h());
    }
    int hit(const wxPoint& p) const
    {
        for (int i = 0; i < int(m_chips.size()); ++i)
            if (cell(i).Contains(p))
                return i;
        return -1;
    }
    void set_hover(int i)
    {
        if (i == m_hover)
            return;
        m_hover = i;
        if (i >= 0 && !m_chips[i].tip.empty())
            SetToolTip(m_chips[i].tip);
        else
            UnsetToolTip();
        Refresh();
    }
    void on_paint(wxPaintEvent&)
    {
        wxAutoBufferedPaintDC dc(this);
        const wxColour outer = GetParent()->GetBackgroundColour();
        dc.SetBackground(wxBrush(outer));
        dc.Clear();
        wxGCDC gdc(dc);
        if (m_style != Style::Outline) {
            gdc.SetPen(*wxTRANSPARENT_PEN);
            gdc.SetBrush(wxBrush(track()));
            gdc.DrawRoundedRectangle(0, 0, GetClientSize().x, GetClientSize().y, FromDIP(9));
        }
        for (int i = 0; i < int(m_chips.size()); ++i) {
            const Chip&  c     = m_chips[i];
            const wxRect r     = cell(i);
            const bool   sel   = i == m_selected;
            const bool   hover = i == m_hover && c.enabled && !sel;
            wxColour     ink;
            if (m_style == Style::Outline) {
                gdc.SetPen(wxPen(sel ? Theme::text() : hover ? wxColour(74, 74, 78) : c.enabled ? outline() : wxColour(34, 34, 36), 1));
                gdc.SetBrush(wxBrush(sel ? Theme::text() : hover ? Theme::hover() : outer));
                gdc.DrawRoundedRectangle(r, FromDIP(8));
                ink = sel ? Theme::bg() : c.enabled ? wxColour(199, 199, 204) : disabled();
            } else {
                const bool light = m_style == Style::SegmentLight;
                if (sel || hover) {
                    gdc.SetPen(*wxTRANSPARENT_PEN);
                    gdc.SetBrush(wxBrush(sel ? (light ? Theme::text() : outline()) : Theme::hover()));
                    gdc.DrawRoundedRectangle(r, FromDIP(7));
                }
                ink = sel ? (light ? Theme::bg() : Theme::text()) : c.enabled ? soft2() : disabled();
            }
            gdc.SetFont(label_font(sel));
            gdc.SetTextForeground(ink);
            const wxString text = wxControl::Ellipsize(c.label, gdc, wxELLIPSIZE_END, std::max(1, r.width - FromDIP(8)));
            const wxSize   ts   = gdc.GetTextExtent(text);
            gdc.DrawText(text, r.x + (r.width - ts.x) / 2, r.y + (r.height - ts.y) / 2);
        }
    }

    std::vector<Chip>        m_chips;
    int                      m_cols;
    Style                    m_style;
    int                      m_selected;
    int                      m_hover { -1 };
    std::function<void(int)> m_on_pick;
};

// The filament's colour as a small round swatch.
class ColourDot : public wxPanel
{
public:
    ColourDot(wxWindow* parent, const wxColour& colour) : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE), m_colour(colour)
    {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        SetMinSize(FromDIP(wxSize(14, 14)));
        Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
            wxAutoBufferedPaintDC dc(this);
            dc.SetBackground(wxBrush(GetParent()->GetBackgroundColour()));
            dc.Clear();
            wxGCDC gdc(dc);
            gdc.SetPen(wxPen(wxColour(255, 255, 255, 51), 1));
            gdc.SetBrush(wxBrush(m_colour));
            const wxSize sz = GetClientSize();
            const int    d  = std::min(sz.x, sz.y) - 1;
            gdc.DrawEllipse((sz.x - d) / 2, (sz.y - d) / 2, d, d);
        });
    }
    void set(const wxColour& c) { m_colour = c; Refresh(); }

private:
    wxColour m_colour;
};

// Placeholder viewport: the dot grid, a bed and a pressurised cylinder that bulges, cracks at the seam and
// loses its cap as the playback runs (the mockup's illustration). Not a rendering of the user's part.
class Viewport : public wxPanel
{
public:
    explicit Viewport(wxWindow* parent) : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE)
    {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        SetMinSize(FromDIP(wxSize(240, 240)));
        Bind(wxEVT_PAINT, &Viewport::on_paint, this);
        Bind(wxEVT_SIZE, [this](wxSizeEvent& e) { Refresh(); e.Skip(); });
    }
    void set_labels(const wxString& left, const wxString& right, const wxString& alert_title, const wxString& alert_text)
    {
        m_left = left, m_right = right, m_alert_title = alert_title, m_alert_text = alert_text;
        Refresh();
    }
    void set_progress(double t)
    {
        if (t != m_t) {
            m_t = t;
            Refresh();
        }
    }

private:
    void on_paint(wxPaintEvent&)
    {
        wxAutoBufferedPaintDC dc(this);
        const wxSize sz = GetClientSize();
        dc.SetBackground(wxBrush(Theme::bg()));
        dc.Clear();
        // The dot grid behind every Slyce viewport: rgba(255,255,255,.17) dots every 22 DIP.
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.SetBrush(wxBrush(wxColour(52, 52, 53)));
        const int step = FromDIP(22), d = std::max(1, FromDIP(2));
        for (int y = step / 2; y < sz.y; y += step)
            for (int x = step / 2; x < sz.x; x += step)
                dc.DrawRectangle(x, y, d, d);

        wxGCDC             gdc(dc);
        wxGraphicsContext* gc = gdc.GetGraphicsContext();
        if (gc == nullptr)
            return;

        // The mockup's 900 x 600 scene, centred below the tags.
        const double top = FromDIP(48);
        const double s   = std::min(sz.x / 900., (sz.y - top) / 600.);
        const double ox  = (sz.x - 900. * s) / 2., oy = top + (sz.y - top - 600. * s) / 2.;
        if (s > 0.) {
            gc->PushState();
            gc->Translate(ox, oy);
            gc->Scale(s, s);
            draw_scene(*gc);
            gc->PopState();
            if (!m_alert_title.empty())
                draw_alert(*gc, ox + 420. * s, oy + 236. * s, sz);
        }
        const double margin = FromDIP(14);
        if (!m_left.empty())
            draw_tag(*gc, m_left, margin, margin, false, sz);
        if (!m_right.empty())
            draw_tag(*gc, m_right, sz.x - margin, margin, true, sz);
    }

    void draw_scene(wxGraphicsContext& gc) const
    {
        const double t = m_t;

        // Bed with its grid.
        wxGraphicsPath bed = gc.CreatePath();
        bed.MoveToPoint(450, 400);
        bed.AddLineToPoint(700, 480);
        bed.AddLineToPoint(450, 560);
        bed.AddLineToPoint(200, 480);
        bed.CloseSubpath();
        gc.SetPen(wxPen(wxColour(255, 255, 255, 56), 1));
        gc.SetBrush(wxBrush(wxColour(18, 18, 19)));
        gc.DrawPath(bed);
        gc.SetPen(wxPen(wxColour(255, 255, 255, 23), 1));
        for (int i = 1; i <= 4; ++i) {
            gc.StrokeLine(450 + 50 * i, 400 + 16 * i, 200 + 50 * i, 480 + 16 * i);
            gc.StrokeLine(450 - 50 * i, 400 + 16 * i, 700 - 50 * i, 480 + 16 * i);
        }

        const wxColour body_fill(230, 230, 232), layer_line(0, 0, 0, 36);

        // Body: bulges sideways from its bottom centre before the burst.
        gc.PushState();
        const double bulge = keyframes(t, { { 0., 1. }, { .55, 1.05 }, { .70, 1.06 }, { 1., 1. } });
        gc.Translate(450, 474);
        gc.Scale(bulge, 1.);
        gc.Translate(-450, -474);
        wxGraphicsPath body = gc.CreatePath();
        body.MoveToPoint(330, 296);
        body.AddLineToPoint(330, 440);
        lower_half(body, 450, 440, 120, 34, true, false);
        body.AddLineToPoint(570, 296);
        lower_half(body, 450, 296, 120, 34, false, false);
        body.CloseSubpath();
        gc.SetPen(*wxTRANSPARENT_PEN);
        gc.SetBrush(wxBrush(body_fill));
        gc.FillPath(body);
        gc.SetPen(wxPen(layer_line, 1));
        for (double y : { 350., 390. }) {
            wxGraphicsPath line = gc.CreatePath();
            lower_half(line, 450, y, 120, 34, true, true);
            gc.StrokePath(line);
        }
        gc.PopState();

        // Cap: torn off along the seam and thrown up and right.
        gc.PushState();
        const double lift = ease_out(keyframes(t, { { 0., 0. }, { .62, 0. }, { 1., 1. } }));
        gc.Translate(450 + 46 * lift, 330 - 120 * lift);
        gc.Rotate(-16. * lift * PI / 180.);
        gc.Translate(-450, -330);
        wxGraphicsPath cap = gc.CreatePath();
        cap.MoveToPoint(330, 150);
        cap.AddLineToPoint(330, 296);
        lower_half(cap, 450, 296, 120, 34, true, false);
        cap.AddLineToPoint(570, 150);
        cap.CloseSubpath();
        gc.SetPen(*wxTRANSPARENT_PEN);
        gc.SetBrush(wxBrush(body_fill));
        gc.FillPath(cap);
        gc.SetPen(wxPen(layer_line, 1));
        for (double y : { 190., 230., 270. }) {
            wxGraphicsPath line = gc.CreatePath();
            lower_half(line, 450, y, 120, 34, true, true);
            gc.StrokePath(line);
        }
        gc.SetPen(wxPen(wxColour(189, 189, 194), 1));
        gc.SetBrush(wxBrush(wxColour(244, 244, 245)));
        gc.DrawEllipse(330, 116, 240, 68);
        gc.SetPen(wxPen(wxColour(10, 10, 11, 128), 1, wxPENSTYLE_SHORT_DASH));
        gc.SetBrush(*wxTRANSPARENT_BRUSH);
        gc.DrawEllipse(380, 130, 140, 40);
        gc.PopState();

        // Stress glowing in the band around the seam.
        const double stress = keyframes(t, { { 0., 0. }, { .55, .35 }, { .66, .5 }, { 1., .12 } });
        if (stress > 0.) {
            wxGraphicsPath band = gc.CreatePath();
            band.MoveToPoint(330, 256);
            lower_half(band, 450, 256, 120, 34, true, false);
            band.AddLineToPoint(570, 336);
            lower_half(band, 450, 336, 120, 34, false, false);
            band.CloseSubpath();
            gc.SetPen(*wxTRANSPARENT_PEN);
            gc.SetBrush(wxBrush(wxColour(255, 69, 58, (unsigned char) std::lround(255. * stress))));
            gc.FillPath(band);
        }

        // The crack running round the seam.
        const double crack = keyframes(t, { { 0., 0. }, { .5, 0. }, { .68, 1. }, { 1., 1. } });
        if (crack > 0.) {
            wxGraphicsPath line = gc.CreatePath();
            lower_half(line, 450, 296, 120, 34, true, true, crack);
            wxPen pen(red_strong(), 4);
            pen.SetCap(wxCAP_ROUND);
            gc.SetPen(pen);
            gc.StrokePath(line);
        }

        // Fragments thrown out at the burst.
        struct Frag { double pts[8]; bool red; double dx, dy, deg; };
        static const Frag frags[] = {
            { { 440, 292, 454, 288, 460, 298, 448, 304 }, false, -70, -40, -140 },
            { { 500, 300, 512, 298, 514, 310, 504, 312 }, false, 90, -60, 160 },
            { { 380, 298, 390, 300, 388, 309, 378, 306 }, true, -110, 10, -90 },
            { { 540, 294, 548, 294, 550, 302, 542, 304 }, false, 120, 30, 200 },
            { { 470, 304, 476, 302, 480, 309, 474, 312 }, true, 20, -140, 120 },
        };
        const double opacity = keyframes(t, { { 0., 0. }, { .64, 0. }, { .68, 1. }, { 1., 0. } });
        if (opacity > 0.) {
            const double p = ease_out(keyframes(t, { { 0., 0. }, { .64, 0. }, { 1., 1. } }));
            for (const Frag& f : frags) {
                const double cx = (f.pts[0] + f.pts[2] + f.pts[4] + f.pts[6]) / 4., cy = (f.pts[1] + f.pts[3] + f.pts[5] + f.pts[7]) / 4.;
                gc.PushState();
                gc.Translate(cx + f.dx * p, cy + f.dy * p);
                gc.Rotate(f.deg * p * PI / 180.);
                gc.Translate(-cx, -cy);
                wxGraphicsPath frag = gc.CreatePath();
                frag.MoveToPoint(f.pts[0], f.pts[1]);
                for (int k = 2; k < 8; k += 2)
                    frag.AddLineToPoint(f.pts[k], f.pts[k + 1]);
                frag.CloseSubpath();
                const wxColour c = f.red ? red_strong() : body_fill;
                gc.SetPen(*wxTRANSPARENT_PEN);
                gc.SetBrush(wxBrush(wxColour(c.Red(), c.Green(), c.Blue(), (unsigned char) std::lround(255. * opacity))));
                gc.FillPath(frag);
                gc.PopState();
            }
        }
    }

    // The red failure callout next to the seam.
    void draw_alert(wxGraphicsContext& gc, double x, double y, const wxSize& sz) const
    {
        const wxFont title_font = font(Label::Head_13), text_font = font(Label::Body_13);
        double tw = 0., th = 0., sw = 0., sh = 0.;
        gc.SetFont(title_font, red());
        gc.GetTextExtent(m_alert_title, &tw, &th);
        gc.SetFont(text_font, red_text());
        gc.GetTextExtent(m_alert_text, &sw, &sh);
        const double px = FromDIP(14), py = FromDIP(10);
        const double w = std::max(tw, sw) + 2 * px, h = th + sh + FromDIP(2) + 2 * py;
        x = std::max(double(FromDIP(8)), std::min(x, sz.x - w - FromDIP(8)));
        gc.SetPen(wxPen(wxColour(255, 69, 58, 140), 1));
        gc.SetBrush(wxBrush(wxColour(58, 16, 14, 235)));
        gc.DrawRoundedRectangle(x, y, w, h, FromDIP(12));
        gc.SetFont(title_font, red());
        gc.DrawText(m_alert_title, x + px, y + py);
        gc.SetFont(text_font, red_text());
        gc.DrawText(m_alert_text, x + px, y + py + th + FromDIP(2));
    }

    // A small label on the viewport, from `x` rightwards, or leftwards when `from_right`.
    void draw_tag(wxGraphicsContext& gc, const wxString& text, double x, double y, bool from_right, const wxSize& sz) const
    {
        const wxFont f = font(Label::Body_13);
        double tw = 0., th = 0.;
        gc.SetFont(f, Theme::text_soft());
        gc.GetTextExtent(text, &tw, &th);
        const double px = FromDIP(10), py = FromDIP(6), w = tw + 2 * px, h = th + 2 * py;
        if (from_right)
            x -= w;
        x = std::max(0., std::min(x, double(sz.x) - w));
        gc.SetPen(*wxTRANSPARENT_PEN);
        gc.SetBrush(wxBrush(section()));
        gc.DrawRoundedRectangle(x, y, w, h, FromDIP(8));
        gc.DrawText(text, x + px, y + py);
    }

    double   m_t { 0. };
    wxString m_left, m_right, m_alert_title, m_alert_text;
};

// The round play / pause button of the playback bar.
class PlayButton : public wxPanel
{
public:
    PlayButton(wxWindow* parent, std::function<void()> on_click)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE), m_on_click(std::move(on_click))
    {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        SetMinSize(FromDIP(wxSize(40, 40)));
        SetCursor(wxCursor(wxCURSOR_HAND));
        Bind(wxEVT_PAINT, &PlayButton::on_paint, this);
        Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& e) {
            if (m_on_click)
                m_on_click();
            e.Skip();
        });
        Bind(wxEVT_ENTER_WINDOW, [this](wxMouseEvent& e) { m_hover = true; Refresh(); e.Skip(); });
        Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent& e) { m_hover = false; Refresh(); e.Skip(); });
        set_playing(false);
    }
    void set_playing(bool playing)
    {
        // TRN Tooltips of the play button on the Simulate page.
        SetToolTip(playing ? _L("Pause") : _L("Play the failure"));
        if (playing != m_playing) {
            m_playing = playing;
            Refresh();
        }
    }

private:
    void on_paint(wxPaintEvent&)
    {
        wxAutoBufferedPaintDC dc(this);
        dc.SetBackground(wxBrush(GetParent()->GetBackgroundColour()));
        dc.Clear();
        wxGCDC             gdc(dc);
        wxGraphicsContext* gc = gdc.GetGraphicsContext();
        if (gc == nullptr)
            return;
        const wxSize sz = GetClientSize();
        const double d  = std::min(sz.x, sz.y) - 1., cx = sz.x / 2., cy = sz.y / 2.;
        gc->SetPen(*wxTRANSPARENT_PEN);
        gc->SetBrush(wxBrush(m_hover ? wxColour(224, 224, 226) : Theme::text()));
        gc->DrawEllipse(cx - d / 2., cy - d / 2., d, d);
        gc->SetBrush(wxBrush(Theme::bg()));
        const double u = FromDIP(14) / 24.; // the mockup's 24-unit icon drawn 14 DIP wide
        if (m_playing) {
            gc->DrawRectangle(cx - 6 * u, cy - 7 * u, 4 * u, 14 * u);
            gc->DrawRectangle(cx + 2 * u, cy - 7 * u, 4 * u, 14 * u);
        } else {
            wxGraphicsPath tri = gc->CreatePath();
            tri.MoveToPoint(cx - 5 * u, cy - 8 * u);
            tri.AddLineToPoint(cx - 5 * u, cy + 8 * u);
            tri.AddLineToPoint(cx + 8 * u, cy);
            tri.CloseSubpath();
            gc->FillPath(tri);
        }
    }

    std::function<void()> m_on_click;
    bool                  m_playing { true }; // set_playing(false) in the ctor sets the tooltip
    bool                  m_hover { false };
};

// The timeline: what is playing, how long it takes, the track with the playhead and what happens along it.
// Click or drag on it to scrub.
class Scrubber : public wxPanel
{
public:
    Scrubber(wxWindow* parent, std::function<void(double)> on_seek)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE), m_on_seek(std::move(on_seek))
    {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        SetMinSize(FromDIP(wxSize(160, 54)));
        SetCursor(wxCursor(wxCURSOR_HAND));
        Bind(wxEVT_PAINT, &Scrubber::on_paint, this);
        Bind(wxEVT_SIZE, [this](wxSizeEvent& e) { Refresh(); e.Skip(); });
        Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& e) {
            if (!HasCapture())
                CaptureMouse();
            m_dragging  = true;
            m_drag_from = m_t;
            seek_to(e.GetX());
            e.Skip();
        });
        Bind(wxEVT_MOTION, [this](wxMouseEvent& e) {
            if (m_dragging && HasCapture())
                seek_to(e.GetX());
            e.Skip();
        });
        Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& e) {
            if (HasCapture())
                ReleaseMouse();
            m_dragging = false;
            Refresh();
            e.Skip();
        });
        // Lost capture cancels the drag: back to where it started.
        Bind(wxEVT_MOUSE_CAPTURE_LOST, [this](wxMouseCaptureLostEvent&) {
            if (!m_dragging)
                return;
            m_dragging = false;
            if (m_on_seek)
                m_on_seek(m_drag_from);
            Refresh();
        });
        Bind(wxEVT_ENTER_WINDOW, [this](wxMouseEvent& e) { m_hover = true; Refresh(); e.Skip(); });
        Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent& e) { m_hover = false; Refresh(); e.Skip(); });
    }
    ~Scrubber() override { release(); }

    void set(const wxString& title, const wxString& note, const std::array<wxString, 3>& stages)
    {
        m_title = title, m_note = note, m_stages = stages;
        Refresh();
    }
    void set_note(const wxString& note) { m_note = note; Refresh(); }
    void set_progress(double t)
    {
        if (t != m_t) {
            m_t = t;
            Refresh();
        }
    }
    // Ends a drag without seeking, before the page is hidden or rebuilt.
    void release()
    {
        if (HasCapture())
            ReleaseMouse();
        m_dragging = false;
    }

private:
    void seek_to(int x)
    {
        const double w = std::max(1, GetClientSize().x);
        if (m_on_seek)
            m_on_seek(std::clamp(x / w, 0., 1.));
    }
    void on_paint(wxPaintEvent&)
    {
        wxAutoBufferedPaintDC dc(this);
        dc.SetBackground(wxBrush(GetParent()->GetBackgroundColour()));
        dc.Clear();
        wxGCDC       gdc(dc);
        const wxSize sz = GetClientSize();

        gdc.SetFont(font(Label::Body_12));
        const wxSize ns = gdc.GetTextExtent(m_note);
        gdc.SetTextForeground(soft2());
        gdc.DrawText(m_note, sz.x - ns.x, 0);
        gdc.SetFont(font(Label::Head_12));
        gdc.SetTextForeground(Theme::text());
        const wxString title = wxControl::Ellipsize(m_title, gdc, wxELLIPSIZE_END, std::max(1, sz.x - ns.x - FromDIP(12)));
        const wxSize   ts    = gdc.GetTextExtent(title);
        gdc.DrawText(title, 0, 0);

        const int y0 = std::max(ts.y, ns.y) + FromDIP(8), th = FromDIP(6);
        gdc.SetPen(*wxTRANSPARENT_PEN);
        gdc.SetBrush(wxBrush(outline()));
        gdc.DrawRoundedRectangle(0, y0, sz.x, th, th / 2.);
        const int filled = int(std::lround(sz.x * m_t));
        if (filled > 0) {
            gdc.SetBrush(wxBrush(Theme::text()));
            gdc.DrawRoundedRectangle(0, y0, std::max(filled, th), th, th / 2.);
        }
        if (m_hover || m_dragging) {
            const int r = FromDIP(6);
            gdc.SetBrush(wxBrush(Theme::text()));
            gdc.DrawEllipse(std::clamp(filled, r, std::max(r, sz.x - r)) - r, y0 + th / 2 - r, 2 * r, 2 * r);
        }

        gdc.SetFont(font(Label::Body_11));
        gdc.SetTextForeground(muted());
        const int ys = y0 + th + FromDIP(6);
        gdc.DrawText(m_stages[0], 0, ys);
        const wxSize ms = gdc.GetTextExtent(m_stages[1]);
        gdc.DrawText(m_stages[1], (sz.x - ms.x) / 2, ys);
        const wxSize rs = gdc.GetTextExtent(m_stages[2]);
        gdc.DrawText(m_stages[2], sz.x - rs.x, ys);
    }

    std::function<void(double)> m_on_seek;
    wxString                    m_title, m_note;
    std::array<wxString, 3>     m_stages;
    double                      m_t { 0. };
    double                      m_drag_from { 0. };
    bool                        m_dragging { false };
    bool                        m_hover { false };
};

// The ranked scenarios: a numbered badge, what fails and at what load. Picking one shows it in the viewport.
class ScenarioList : public wxPanel
{
public:
    struct Row { wxString what; wxString when; };

    ScenarioList(wxWindow* parent, std::vector<Row> rows, int selected, std::function<void(int)> on_pick)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE)
        , m_rows(std::move(rows)), m_selected(selected), m_on_pick(std::move(on_pick))
    {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        SetMinSize(wxSize(FromDIP(200), int(m_rows.size()) * row_h()));
        Bind(wxEVT_PAINT, &ScenarioList::on_paint, this);
        Bind(wxEVT_SIZE, [this](wxSizeEvent& e) { Refresh(); e.Skip(); });
        Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& e) {
            const int i = e.GetY() / row_h();
            if (i >= 0 && i < int(m_rows.size()) && i != m_selected) {
                m_selected = i;
                Refresh();
                if (m_on_pick)
                    m_on_pick(i);
            }
            e.Skip();
        });
        Bind(wxEVT_MOTION, [this](wxMouseEvent& e) {
            const int i = e.GetY() / row_h();
            set_hover(i >= 0 && i < int(m_rows.size()) ? i : -1);
            e.Skip();
        });
        Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent& e) { set_hover(-1); e.Skip(); });
    }

private:
    int  row_h() const { return FromDIP(46); }
    void set_hover(int i)
    {
        if (i == m_hover)
            return;
        m_hover = i;
        if (i >= 0)
            SetToolTip(m_rows[i].what + "\n" + m_rows[i].when);
        else
            UnsetToolTip();
        Refresh();
    }
    void on_paint(wxPaintEvent&)
    {
        wxAutoBufferedPaintDC dc(this);
        dc.SetBackground(wxBrush(GetParent()->GetBackgroundColour()));
        dc.Clear();
        wxGCDC    gdc(dc);
        const int w = GetClientSize().x, badge = FromDIP(22), pad = FromDIP(6);
        for (int i = 0; i < int(m_rows.size()); ++i) {
            const int y = i * row_h();
            if (i == m_selected || i == m_hover) {
                gdc.SetPen(*wxTRANSPARENT_PEN);
                gdc.SetBrush(wxBrush(i == m_selected ? Theme::hover() : wxColour(30, 30, 32)));
                gdc.DrawRoundedRectangle(0, y + FromDIP(1), w, row_h() - FromDIP(2), FromDIP(8));
            }
            gdc.SetPen(*wxTRANSPARENT_PEN);
            gdc.SetBrush(wxBrush(i == m_selected ? Theme::text() : outline()));
            gdc.DrawRoundedRectangle(pad, y + FromDIP(6), badge, badge, FromDIP(6));
            const wxString rank = wxString::Format("%d", i + 1);
            gdc.SetFont(font(Label::Head_12));
            gdc.SetTextForeground(i == m_selected ? Theme::bg() : Theme::text());
            const wxSize rs = gdc.GetTextExtent(rank);
            gdc.DrawText(rank, pad + (badge - rs.x) / 2, y + FromDIP(6) + (badge - rs.y) / 2);

            const int x = pad + badge + FromDIP(10), tw = std::max(1, w - x - pad);
            gdc.SetFont(font(Label::Head_13));
            gdc.SetTextForeground(Theme::text());
            const wxString what = wxControl::Ellipsize(m_rows[i].what, gdc, wxELLIPSIZE_END, tw);
            const wxSize   ws   = gdc.GetTextExtent(what);
            gdc.DrawText(what, x, y + FromDIP(5));
            gdc.SetFont(font(Label::Body_12));
            gdc.SetTextForeground(soft2());
            gdc.DrawText(wxControl::Ellipsize(m_rows[i].when, gdc, wxELLIPSIZE_END, tw), x, y + FromDIP(5) + ws.y);
        }
    }

    std::vector<Row>         m_rows;
    int                      m_selected;
    int                      m_hover { -1 };
    std::function<void(int)> m_on_pick;
};

// The safe-rating tiles: blue, the colour of notices.
class RatingTiles : public wxPanel
{
public:
    struct Tile { wxString label; wxString value; };

    RatingTiles(wxWindow* parent, std::vector<Tile> tiles) : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE), m_tiles(std::move(tiles))
    {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        SetMinSize(FromDIP(wxSize(200, 60)));
        Bind(wxEVT_PAINT, &RatingTiles::on_paint, this);
        Bind(wxEVT_SIZE, [this](wxSizeEvent& e) { Refresh(); e.Skip(); });
    }

private:
    void on_paint(wxPaintEvent&)
    {
        wxAutoBufferedPaintDC dc(this);
        dc.SetBackground(wxBrush(GetParent()->GetBackgroundColour()));
        dc.Clear();
        if (m_tiles.empty())
            return;
        wxGCDC       gdc(dc);
        const wxSize sz  = GetClientSize();
        const int    gap = FromDIP(8), n = int(m_tiles.size());
        const int    w   = (sz.x - (n - 1) * gap) / n, pad = FromDIP(10);
        for (int i = 0; i < n; ++i) {
            const int x = i * (w + gap);
            gdc.SetPen(wxPen(blue_border(), 1));
            gdc.SetBrush(wxBrush(blue_bg()));
            gdc.DrawRoundedRectangle(x, 0, w, sz.y, FromDIP(10));
            gdc.SetFont(font(Label::Body_11));
            gdc.SetTextForeground(blue_label());
            const wxSize ls = gdc.GetTextExtent(m_tiles[i].label);
            gdc.DrawText(wxControl::Ellipsize(m_tiles[i].label, gdc, wxELLIPSIZE_END, std::max(1, w - 2 * pad)), x + pad, FromDIP(8));
            gdc.SetFont(font(Label::Head_16));
            gdc.SetTextForeground(blue());
            gdc.DrawText(wxControl::Ellipsize(m_tiles[i].value, gdc, wxELLIPSIZE_END, std::max(1, w - 2 * pad)), x + pad, FromDIP(8) + ls.y + FromDIP(2));
        }
    }

    std::vector<Tile> m_tiles;
};

} // namespace sim

namespace {

// A rounded section of a side panel, with a vertical sizer for its rows.
struct Section
{
    sim::Card*  card;
    wxBoxSizer* body;

    void add(wxWindow* w, int proportion = 0, int flags = wxEXPAND) { gap(); body->Add(w, proportion, flags); }
    void add(wxSizer* s, int proportion = 0, int flags = wxEXPAND) { gap(); body->Add(s, proportion, flags); }
    void gap()
    {
        if (!body->IsEmpty())
            body->AddSpacer(card->FromDIP(10));
    }
};

Section add_section(wxWindow* parent, wxSizer* into)
{
    auto* card = new sim::Card(parent, section(), 14);
    auto* body = new wxBoxSizer(wxVERTICAL);
    auto* pad  = new wxBoxSizer(wxVERTICAL);
    pad->Add(body, 1, wxEXPAND | wxALL, card->FromDIP(14));
    card->SetSizer(pad);
    into->Add(card, 0, wxEXPAND | wxBOTTOM, card->FromDIP(10));
    return { card, body };
}

// The small upper-case title of a section, with an optional soft note on the right.
wxSizer* section_title(wxWindow* parent, const wxString& title, const wxString& aside = wxEmptyString)
{
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(add_text(parent, title.Upper(), Label::Body_11, muted()), 0, wxALIGN_CENTER_VERTICAL);
    row->AddStretchSpacer();
    if (!aside.empty())
        row->Add(add_text(parent, aside, Label::Body_12, muted()), 0, wxALIGN_CENTER_VERTICAL);
    return row;
}

// A label and a value one above the other, as the stats of the mockup.
wxSizer* stat_block(wxWindow* parent, const wxString& label, const wxString& value)
{
    auto* col = new wxBoxSizer(wxVERTICAL);
    col->Add(add_text(parent, label, Label::Body_12, soft2()));
    col->Add(add_text(parent, value, Label::Head_16, Theme::text()));
    return col;
}

wxSizer* two_stats(wxWindow* parent, wxSizer* a, wxSizer* b)
{
    auto* grid = new wxGridSizer(1, 2, 0, parent->FromDIP(8));
    grid->Add(a, 0, wxEXPAND);
    grid->Add(b, 0, wxEXPAND);
    return grid;
}

// A read-only Orca combo box with `choices`, `selected` picked.
::ComboBox* add_choice(wxWindow* parent, const std::vector<wxString>& choices, int selected)
{
    auto* c = new ::ComboBox(parent, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(parent->FromDIP(150), -1), 0, nullptr, wxCB_READONLY);
    for (const wxString& s : choices)
        c->Append(s);
    c->SetSelection(selected);
    return c;
}

wxSizer* labelled(wxWindow* parent, const wxString& label, wxWindow* control)
{
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(add_text(parent, label, Label::Body_13, Theme::text()), 0, wxALIGN_CENTER_VERTICAL);
    row->AddStretchSpacer();
    row->Add(control, 0, wxALIGN_CENTER_VERTICAL);
    return row;
}

const int RAMP_RATES[] = { 1, 2, 5, 10, 20 }; // psi / s
const int SPEED_FACTORS[] = { 1, 10, 100 };   // real time, 10x and 100x slower

} // namespace

// ---- The page ----

SimulatePanel::SimulatePanel(wxWindow* parent)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL | wxBORDER_NONE)
    , m_material(material_for_first_filament())
    , m_report(placeholder_report())
    , m_timer(this)
{
    SetBackgroundColour(Theme::bg());
    Bind(wxEVT_TIMER, &SimulatePanel::on_timer, this, m_timer.GetId());
    // A hidden page never animates; a shown one picks up a filament changed meanwhile.
    Bind(wxEVT_SHOW, [this](wxShowEvent& e) {
        if (e.IsShown())
            update_material();
        else {
            if (m_scrubber != nullptr)
                m_scrubber->release();
            pause();
        }
        e.Skip();
    });
    build();
}

SimulatePanel::~SimulatePanel() { m_timer.Stop(); }

SimReport SimulatePanel::placeholder_report()
{
    // The mockup's numbers (Simulate.dc.html). Illustrations, not results: nothing here is computed.
    SimReport r;
    r.placeholder = true;
    // TRN Title of the Simulate page's report: the part tested (an air chamber) and the test (pressure).
    r.title = _L("Air chamber · pressure");
    // TRN Placeholder failure on the Simulate page; %1% is a pressure.
    r.headline = format_wxstr(_L("Layer split at %1% psi"), num(52));
    // TRN Placeholder failure location on the Simulate page; %1% and %2% are layer numbers.
    r.location           = format_wxstr(_L("Layers %1%–%2%, starting at the seam"), 14, 15);
    r.failure_psi        = 52.;
    r.range_min_psi      = 52.;
    r.range_max_psi      = 80.;
    r.stored_energy_j    = 38.;
    r.peak_stress_mpa    = 20.1;
    r.deformation_scale  = 20;
    // TRN Placeholder ranked failure scenarios on the Simulate page.
    r.scenarios = { { _L("Splits between layers at the seam"), 52., _L("most runs") },
                    { _L("Wall bulges, cracks across lines"), 71., _L("if layers bond well") },
                    { _L("Lid pushed off its threads"), 80., _L("rare") } };
    r.safety_factor      = 3.;
    r.safe_short_psi     = 17.;
    r.safe_sustained_psi = 9.;
    r.safe_repeated_psi  = 6.;
    r.window_ms          = 300.;
    // TRN What happens at the start, middle and end of a burst on the Simulate page's timeline.
    r.stages = { { _L("wall bulges"), _L("crack runs round the seam"), _L("cap tears off") } };
    return r;
}

SimMaterial SimulatePanel::material_for_first_filament()
{
    SimMaterial m;
    m.colour = Theme::text_soft();
    if (const PresetBundle* bundle = wxGetApp().preset_bundle) {
        if (!bundle->filament_presets.empty())
            m.filament = bundle->filament_presets.front();
        const auto* colours = bundle->project_config.option<ConfigOptionStrings>("filament_colour");
        if (colours != nullptr && !colours->values.empty()) {
            const wxColour c(from_u8(colours->values.front()));
            if (c.IsOk())
                m.colour = c;
        }
    }
    // Placeholder strengths: Bambu PLA Tough+ (data sheet V3.0, quoted in decision 0004), whatever the
    // filament. The data-sheet table of 0004 replaces these with the filament's own values.
    m.along_layers_mpa  = 34.9;
    m.across_layers_mpa = 20.9;
    m.placeholder       = true;
    m.calibrated        = false;
    return m;
}

void SimulatePanel::set_report(const SimReport& report)
{
    m_report   = report;
    m_scenario = 0;
    m_t        = 0.;
    pause();
    build();
}

void SimulatePanel::msw_rescale() { build(); }

void SimulatePanel::sys_color_changed() { build(); }

void SimulatePanel::build()
{
    wxWindowUpdateLocker lock(this);
    if (m_scrubber != nullptr)
        m_scrubber->release();
    m_viewport = nullptr, m_play = nullptr, m_scrubber = nullptr, m_scenarios = nullptr;
    m_material_dot = nullptr, m_material_name = nullptr, m_detail_note = nullptr, m_ramp = nullptr;
    SetSizer(nullptr); // deletes the old sizer before its windows go
    DestroyChildren();

    SetFont(font(Label::Body_13));
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    const int m = FromDIP(16);
    row->Add(build_left(this), 0, wxEXPAND | wxLEFT | wxTOP | wxBOTTOM, m);
    row->Add(build_centre(this), 1, wxEXPAND | wxALL, m);
    row->Add(build_right(this), 0, wxEXPAND | wxRIGHT | wxTOP | wxBOTTOM, m);
    SetSizer(row);
    Layout();
    update_playback();
}

wxWindow* SimulatePanel::build_left(wxWindow* parent)
{
    auto* card  = new sim::Card(parent, Theme::surface(), 20, border());
    card->SetMinSize(wxSize(FromDIP(COLUMN_W), -1));
    auto* outer = new wxBoxSizer(wxVERTICAL);

    auto* scroll = new wxScrolledWindow(card, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL | wxBORDER_NONE);
    scroll->SetBackgroundColour(Theme::surface());
    scroll->SetScrollRate(0, FromDIP(12));
    scroll->SetMinSize(wxSize(-1, FromDIP(120)));
    auto* col = new wxBoxSizer(wxVERTICAL);

    // Header: the workspace and the way back to Prepare.
    auto* head = new wxBoxSizer(wxHORIZONTAL);
    head->Add(add_text(scroll, _L("Simulate"), Label::Head_16, Theme::text()), 0, wxALIGN_CENTER_VERTICAL);
    head->AddStretchSpacer();
    wxStaticText* back = add_text(scroll, _L("Prepare"), Label::Body_12, Theme::text());
    wxFont        link = back->GetFont();
    link.SetUnderlined(true);
    back->SetFont(link);
    back->SetCursor(wxCursor(wxCURSOR_HAND));
    back->Bind(wxEVT_LEFT_UP, [](wxMouseEvent& e) {
        if (MainFrame* frame = wxGetApp().mainframe) {
            frame->request_select_tab(TAB_ID_PREPARE);
            frame->Raise(); // the page may be in its own window
        }
        e.Skip();
    });
    head->Add(back, 0, wxALIGN_CENTER_VERTICAL);
    col->Add(head, 0, wxEXPAND | wxBOTTOM, FromDIP(12));

    // Test picker. Only the pressure test has its options here so far; the others come with the solver.
    {
        Section s = add_section(scroll, col);
        s.add(section_title(s.card, _L_CONTEXT("Test", "Simulation")));
        const wxString later = _L("Not available yet: the simulation solver is not built.");
        const std::vector<std::pair<SimTest, wxString>> tests {
            { SimTest::StandOnIt, _L_CONTEXT("Stand on it", "Simulation test") }, { SimTest::Drop, _L_CONTEXT("Drop", "Simulation test") },
            { SimTest::Pressure, _L_CONTEXT("Pressure", "Simulation test") },     { SimTest::Squeeze, _L_CONTEXT("Squeeze", "Simulation test") },
            { SimTest::Hinge, _L_CONTEXT("Hinge", "Simulation test") },           { SimTest::HotCar, _L_CONTEXT("Hot car", "Simulation test") } };
        std::vector<sim::Chips::Chip> chips;
        int selected = -1, waiting = 0;
        for (size_t i = 0; i < tests.size(); ++i) {
            const bool on = tests[i].first == SimTest::Pressure;
            chips.push_back({ tests[i].second, on, on ? wxString() : later });
            waiting += on ? 0 : 1;
            if (tests[i].first == m_test)
                selected = int(i);
        }
        s.add(new sim::Chips(s.card, std::move(chips), 3, sim::Chips::Style::Outline, selected, [this, tests](int i) { m_test = tests[size_t(i)].first; }));
        // TRN Under the test picker of the Simulate page; %1% is how many tests are not available yet.
        s.add(add_note(s.card, format_wxstr(_L_PLURAL("%1% more test comes with the solver.", "%1% more tests come with the solver.", unsigned(waiting)), waiting)));
    }

    // Pressure emitter (decision 0004): form, profile over time, ramp rate and gas supply.
    {
        Section s = add_section(scroll, col);
        // TRN Chamber the pressure emitter fills on the Simulate page; %1% is its number.
        s.add(section_title(s.card, _L("Pressure emitter"), format_wxstr(_L("Chamber %1%"), m_emitter.chamber)));
        s.add(new sim::Chips(s.card,
                             { { _L_CONTEXT("Ball", "Pressure emitter form") }, { _L_CONTEXT("Jet", "Pressure emitter form") },
                               { _L_CONTEXT("Face", "Pressure emitter form") }, { _L_CONTEXT("Fill", "Pressure emitter form") } },
                             4, sim::Chips::Style::Segment, int(m_emitter.form), [this](int i) { m_emitter.form = SimEmitter::Form(i); }));

        ::ComboBox* profile = add_choice(s.card, { _L("Ramp until failure"), _L("Pulse"), _L("Steady") }, int(m_emitter.profile));
        profile->Bind(wxEVT_COMBOBOX, [this](wxCommandEvent& e) {
            m_emitter.profile = SimEmitter::Profile(std::max(0, e.GetSelection()));
            if (m_ramp != nullptr)
                m_ramp->Enable(m_emitter.profile == SimEmitter::Profile::RampUntilFailure);
            e.Skip();
        });
        s.add(labelled(s.card, _L_CONTEXT("Profile", "Pressure emitter"), profile));

        std::vector<wxString> rates;
        int rate_sel = 0;
        for (size_t i = 0; i < std::size(RAMP_RATES); ++i) {
            // TRN Ramp rate of a pressure emitter, in pounds per square inch per second.
            rates.push_back(format_wxstr(_L("%1% psi / s"), RAMP_RATES[i]));
            if (RAMP_RATES[i] == m_emitter.ramp_psi_per_s)
                rate_sel = int(i);
        }
        m_ramp = add_choice(s.card, rates, rate_sel);
        m_ramp->Enable(m_emitter.profile == SimEmitter::Profile::RampUntilFailure);
        m_ramp->Bind(wxEVT_COMBOBOX, [this](wxCommandEvent& e) {
            const int i = e.GetSelection();
            if (i >= 0 && i < int(std::size(RAMP_RATES)))
                m_emitter.ramp_psi_per_s = RAMP_RATES[i];
            e.Skip();
        });
        s.add(labelled(s.card, _L("Ramp rate"), m_ramp));

        ::ComboBox* gas = add_choice(s.card, { _L("Air, unlimited"), _L("CO2, unlimited"), _L("Water, unlimited") }, int(m_emitter.gas));
        gas->Bind(wxEVT_COMBOBOX, [this](wxCommandEvent& e) {
            m_emitter.gas = SimEmitter::Gas(std::max(0, e.GetSelection()));
            e.Skip();
        });
        s.add(labelled(s.card, _L_CONTEXT("Gas", "Pressure emitter"), gas));
    }

    // Material of the first filament: the name is real, the strengths are placeholders.
    {
        Section s = add_section(scroll, col);
        s.add(section_title(s.card, _L("Material · from filament")));
        auto* name_row = new wxBoxSizer(wxHORIZONTAL);
        m_material_dot = new sim::ColourDot(s.card, m_material.colour);
        name_row->Add(m_material_dot, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(10));
        m_material_name = new wxStaticText(s.card, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(FromDIP(WRAP_W - 24), -1),
                                           wxST_ELLIPSIZE_END | wxST_NO_AUTORESIZE);
        m_material_name->SetFont(font(Label::Head_14));
        m_material_name->SetForegroundColour(Theme::text());
        m_material_name->SetBackgroundColour(section());
        name_row->Add(m_material_name, 1, wxALIGN_CENTER_VERTICAL);
        s.add(name_row);
        const wxString mpa = " MPa";
        s.add(two_stats(s.card, stat_block(s.card, _L("Along layers"), num(m_material.along_layers_mpa) + mpa),
                        stat_block(s.card, _L("Across layers"), num(m_material.across_layers_mpa) + mpa)));
        // TRN Under the material strengths on the Simulate page, while they are not the filament's own.
        s.add(add_note(s.card, _L("Placeholder strengths from a sample data sheet, not this filament's. Not calibrated with your prints yet.")));
        m_material.filament.clear(); // update_material() fills the name
        update_material();
    }

    // Detail level: the speed modes of decision 0004.
    {
        Section s = add_section(scroll, col);
        s.add(section_title(s.card, _L_CONTEXT("Detail", "Simulation")));
        s.add(new sim::Chips(s.card,
                             { { _L_CONTEXT("Preview", "Simulation detail") }, { _L_CONTEXT("Standard", "Simulation detail") },
                               { _L_CONTEXT("Detailed", "Simulation detail") } },
                             3, sim::Chips::Style::Segment, int(m_detail), [this](int i) {
                                 m_detail = SimDetail(i);
                                 update_detail_note();
                             }));
        m_detail_note = add_note(s.card, wxEmptyString);
        s.add(m_detail_note);
        update_detail_note();
    }

    scroll->SetSizer(col);
    scroll->FitInside();
    outer->Add(scroll, 1, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, FromDIP(14));

    // Run: off until the solver exists (decision 0004).
    ::Button* run = add_button(card, _L("Run test"), true);
    not_yet(run);
    outer->Add(run, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, FromDIP(14));
    wxStaticText* why = add_text(card, _L("Not available yet: the simulation solver is not built."), Label::Body_12, muted());
    why->Wrap(FromDIP(COLUMN_W - 28));
    outer->Add(why, 0, wxALL, FromDIP(14));

    card->SetSizer(outer);
    return card;
}

wxSizer* SimulatePanel::build_centre(wxWindow* parent)
{
    auto* box  = new wxBoxSizer(wxVERTICAL);
    m_viewport = new sim::Viewport(parent);
    box->Add(m_viewport, 1, wxEXPAND);

    auto* bar = new sim::Card(parent, Theme::surface(), 14, border());
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    m_play    = new sim::PlayButton(bar, [this] {
        if (m_playing)
            pause();
        else
            play();
    });
    row->Add(m_play, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(14));
    m_scrubber = new sim::Scrubber(bar, [this](double t) { seek(t); });
    row->Add(m_scrubber, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(14));
    std::vector<sim::Chips::Chip> speeds;
    // TRN Playback speed of a failure on the Simulate page.
    speeds.push_back({ _L("Real time") });
    for (int factor : { 10, 100 })
        // TRN Playback speed of a failure on the Simulate page; %1% is how many times slower than real time.
        speeds.push_back({ format_wxstr(_L("%1%× slower"), factor) });
    auto* chips = new sim::Chips(bar, std::move(speeds), 3, sim::Chips::Style::SegmentLight, m_speed, [this](int i) {
        m_speed = i;
        update_playback();
    });
    chips->SetMinSize(wxSize(std::max(chips->GetMinSize().x, FromDIP(270)), chips->GetMinSize().y));
    row->Add(chips, 0, wxALIGN_CENTER_VERTICAL);
    auto* pad = new wxBoxSizer(wxVERTICAL);
    pad->Add(row, 1, wxEXPAND | wxLEFT | wxRIGHT | wxTOP | wxBOTTOM, FromDIP(12));
    bar->SetSizer(pad);
    box->Add(bar, 0, wxEXPAND | wxTOP, FromDIP(12));

    // TRN Title of the Simulate page's timeline; %1% is the length of the failure clip in milliseconds.
    m_scrubber->set(format_wxstr(_L("Failure, %1% ms around the burst"), num(m_report.window_ms, 0)), wxEmptyString, m_report.stages);

    const int n = int(m_report.scenarios.size());
    m_viewport->set_labels(
        n > 0 ?
            // TRN Tag on the Simulate viewport: how much the deformation is exaggerated, and which scenario plays.
            format_wxstr(_L("Deformation ×%1% · Scenario %2% of %3%"), m_report.deformation_scale, m_scenario + 1, n) :
            // TRN Tag on the Simulate viewport: how much the deformation is exaggerated.
            format_wxstr(_L("Deformation ×%1%"), m_report.deformation_scale),
        m_report.placeholder ? _L("Illustration, not a real result") : wxString(), m_report.headline.Upper(), m_report.location);
    return box;
}

wxWindow* SimulatePanel::build_right(wxWindow* parent)
{
    auto* card = new sim::Card(parent, Theme::surface(), 20, border());
    card->SetMinSize(wxSize(FromDIP(COLUMN_W), -1));
    auto* outer = new wxBoxSizer(wxVERTICAL);

    auto* scroll = new wxScrolledWindow(card, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL | wxBORDER_NONE);
    scroll->SetBackgroundColour(Theme::surface());
    scroll->SetScrollRate(0, FromDIP(12));
    scroll->SetMinSize(wxSize(-1, FromDIP(120)));
    auto* col = new wxBoxSizer(wxVERTICAL);

    col->Add(add_text(scroll, m_report.title, Label::Head_16, Theme::text()), 0, wxBOTTOM, FromDIP(12));

    if (m_report.placeholder) {
        // Blue, the colour of notices: nothing on this page is a computed result yet.
        auto* notice = new sim::Card(scroll, blue_bg(), 12, blue_border());
        auto* pad    = new wxBoxSizer(wxVERTICAL);
        wxStaticText* t = add_text(notice, _L("Placeholder data: every number here is an illustration, not a result. The solver is not built yet."),
                                   Label::Body_12, blue_label());
        t->Wrap(FromDIP(WRAP_W));
        pad->Add(t, 0, wxALL, FromDIP(12));
        notice->SetSizer(pad);
        col->Add(notice, 0, wxEXPAND | wxBOTTOM, FromDIP(10));
    }

    // Failure report.
    {
        Section s = add_section(scroll, col);
        s.add(section_title(s.card, _L("Failure report")));
        auto* big = new wxBoxSizer(wxHORIZONTAL);
        big->Add(add_text(s.card, psi(m_report.failure_psi), Label::Head_24, red()), 0, wxALIGN_BOTTOM | wxRIGHT, FromDIP(8));
        // TRN Next to the failure pressure in the Simulate report.
        big->Add(add_text(s.card, _L("burst, worst likely case"), Label::Body_13, Theme::text_soft()), 0, wxALIGN_BOTTOM | wxBOTTOM, FromDIP(4));
        s.add(big);
        wxStaticText* where = add_text(s.card, m_report.location, Label::Body_13, Theme::text_soft());
        where->Wrap(FromDIP(WRAP_W));
        s.add(where);
        // TRN In the Simulate report; %1% and %2% are the lowest and highest failure pressures of the scenarios.
        s.add(add_text(s.card, format_wxstr(_L("Range across scenarios %1%–%2% psi"), num(m_report.range_min_psi), num(m_report.range_max_psi)),
                       Label::Body_13, Theme::text_soft()));
        auto* rule = new wxPanel(s.card, wxID_ANY, wxDefaultPosition, wxSize(-1, 1), wxBORDER_NONE);
        rule->SetBackgroundColour(outline());
        s.add(rule);
        s.add(two_stats(s.card, stat_block(s.card, _L("Stored energy"), num(m_report.stored_energy_j) + " J"),
                        stat_block(s.card, _L("Peak stress"), num(m_report.peak_stress_mpa) + " MPa")));
        // TRN Everyday comparison in the Simulate report; %1% is an energy in joules, %2% a height in metres.
        s.add(add_note(s.card, format_wxstr(_L("%1% J is about dropping 1 kg from %2% m."), num(m_report.stored_energy_j),
                                            num(m_report.stored_energy_j / 9.81))));
    }

    // Ranked scenarios.
    if (!m_report.scenarios.empty()) {
        Section   s = add_section(scroll, col);
        const int n = int(m_report.scenarios.size());
        // TRN Count beside "Ranked scenarios" in the Simulate report.
        s.add(section_title(s.card, _L("Ranked scenarios"), format_wxstr(_L_PLURAL("%1% scenario", "%1% scenarios", unsigned(n)), n)));
        std::vector<sim::ScenarioList::Row> rows;
        for (const SimScenario& sc : m_report.scenarios)
            // TRN A ranked scenario's load and how often it happens, e.g. "52 psi · most runs".
            rows.push_back({ sc.what, format_wxstr(_L("%1% · %2%"), psi(sc.failure_psi), sc.how_often) });
        m_scenarios = new sim::ScenarioList(s.card, std::move(rows), m_scenario, [this](int i) {
            m_scenario = i;
            const int count = int(m_report.scenarios.size());
            if (m_viewport != nullptr)
                m_viewport->set_labels(format_wxstr(_L("Deformation ×%1% · Scenario %2% of %3%"), m_report.deformation_scale, i + 1, count),
                                       m_report.placeholder ? _L("Illustration, not a real result") : wxString(), m_report.headline.Upper(),
                                       m_report.location);
            seek(0.);
        });
        s.add(m_scenarios);
    }

    // Safe rating: the low end of the range divided by a safety factor, per kind of load.
    {
        Section s = add_section(scroll, col);
        // TRN Beside "Safe rating" in the Simulate report; %1% is the safety factor the failure load is divided by.
        s.add(section_title(s.card, _L("Safe rating"), format_wxstr(_L("÷%1% safety factor"), num(m_report.safety_factor))));
        s.add(new sim::RatingTiles(s.card, { { _L("Short-term"), psi(m_report.safe_short_psi) },
                                             { _L("Sustained"), psi(m_report.safe_sustained_psi) },
                                             { _L("Repeated"), psi(m_report.safe_repeated_psi) } }));
        s.add(add_note(s.card, _L("Estimate until calibrated with your own test prints.")));
    }

    scroll->SetSizer(col);
    scroll->FitInside();
    outer->Add(scroll, 1, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, FromDIP(14));

    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    ::Button* retest = add_button(card, _L("Reinforce and retest"), true);
    not_yet(retest);
    buttons->Add(retest, 1, wxEXPAND | wxRIGHT, FromDIP(8));
    ::Button* compare = add_button(card, _L_CONTEXT("Compare", "Simulation"), false);
    not_yet(compare);
    buttons->Add(compare, 0, wxEXPAND);
    outer->Add(buttons, 0, wxEXPAND | wxALL, FromDIP(14));

    card->SetSizer(outer);
    return card;
}

void SimulatePanel::update_material()
{
    SimMaterial m = material_for_first_filament();
    if (m.filament == m_material.filament && m.colour == m_material.colour && m_material_name != nullptr && !m_material_name->GetLabel().empty())
        return;
    m_material = std::move(m);
    if (m_material_name != nullptr) {
        const wxString name = m_material.filament.empty() ? _L("No filament") : from_u8(m_material.filament);
        m_material_name->SetLabel(name);
        m_material_name->SetToolTip(name);
    }
    if (m_material_dot != nullptr)
        m_material_dot->set(m_material.colour);
}

void SimulatePanel::update_detail_note()
{
    if (m_detail_note == nullptr)
        return;
    wxString note;
    switch (m_detail) {
    // TRN Speed modes of a simulation (Preview / Standard / Detailed), shown under the detail picker.
    case SimDetail::Preview: note = _L("Seconds. A coarse model with averaged infill, updated as settings change."); break;
    case SimDetail::Standard: note = _L("Minutes. Layer directions and walls included; the default for reports."); break;
    case SimDetail::Detailed: note = _L("Can run overnight in the background. The actual sliced lines where it fails."); break;
    }
    m_detail_note->SetLabel(note);
    m_detail_note->Wrap(-1); // wx 3.3 skips a second Wrap() at the same width
    m_detail_note->Wrap(FromDIP(WRAP_W));
    if (wxWindow* section = m_detail_note->GetParent()) {
        section->Layout();
        if (wxWindow* scroll = section->GetParent()) {
            scroll->Layout();
            scroll->FitInside();
        }
    }
}

double SimulatePanel::playback_ms() const
{
    return std::max(1., m_report.window_ms * SPEED_FACTORS[std::clamp(m_speed, 0, 2)]);
}

void SimulatePanel::update_playback()
{
    if (m_viewport != nullptr)
        m_viewport->set_progress(m_t);
    if (m_play != nullptr)
        m_play->set_playing(m_playing);
    if (m_scrubber != nullptr) {
        m_scrubber->set_progress(m_t);
        const double seconds = playback_ms() / 1000.;
        m_scrubber->set_note(m_speed == 0 ?
                                 // TRN Beside the Simulate timeline at real-time speed; %1% is a duration in seconds.
                                 format_wxstr(_L("plays in %1% s, as it would happen"), num(seconds, 2)) :
                                 // TRN Beside the Simulate timeline when slowed down; %1% is a duration in seconds.
                                 format_wxstr(_L("plays in %1% s"), num(seconds, 1)));
    }
}

void SimulatePanel::play()
{
    if (m_t >= 1.)
        m_t = 0.;
    m_playing   = true;
    m_last_tick = std::chrono::steady_clock::now();
    m_timer.Start(16);
    update_playback();
}

void SimulatePanel::pause()
{
    m_timer.Stop();
    m_playing = false;
    update_playback();
}

void SimulatePanel::seek(double t)
{
    m_t = std::clamp(t, 0., 1.);
    if (m_playing) {
        m_timer.Stop();
        m_playing = false;
    }
    update_playback();
}

void SimulatePanel::on_timer(wxTimerEvent&)
{
    if (!IsShownOnScreen()) {
        pause();
        return;
    }
    const auto   now = std::chrono::steady_clock::now();
    const double dt  = std::chrono::duration<double, std::milli>(now - m_last_tick).count();
    m_last_tick      = now;
    m_t              = std::min(1., m_t + dt / playback_ms());
    if (m_t >= 1.)
        pause();
    else
        update_playback();
}

} } } // namespace Slic3r::GUI::Slyce
