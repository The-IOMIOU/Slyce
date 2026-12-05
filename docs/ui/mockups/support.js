// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
// Minimal stand-alone runtime for the Slyce UI mockups (*.dc.html), so they open in any browser.
// Supports what the mockups use: {{expr}} in text and attributes, <sc-for list as>, <sc-if value>,
// on* event attributes bound to functions, <helmet> head content, a DCLogic base class with
// props defaults (data-props) and setState. Initial state can be overridden with
// #state={"key":value} in the URL, e.g. Main.dc.html#state={"phase":"split"}.
(function () {
  'use strict';
  window.DCLogic = class {
    constructor(props) { this.props = props || {}; this.state = {}; }
    setState(p) { Object.assign(this.state, typeof p === 'function' ? p(this.state, this.props) : p); schedule(); }
  };
  let comp = null, tplRoot = null, mount = null, pending = false;
  const schedule = () => { if (!pending) { pending = true; requestAnimationFrame(() => { pending = false; render(); }); } };
  const cache = new Map();
  const evalExpr = (expr, scope) => {
    let f = cache.get(expr);
    if (!f) { f = new Function('__s', 'with (__s) { return (' + expr + '); }'); cache.set(expr, f); }
    try { return f(scope); } catch (e) { console.warn('expr failed:', expr, e); return undefined; }
  };
  const ONE = /^\s*\{\{([\s\S]+?)\}\}\s*$/;
  const ANY = /\{\{([\s\S]+?)\}\}/g;
  const interp = (s, scope) => s.replace(ANY, (_, e) => { const v = evalExpr(e, scope); return v == null ? '' : String(v); });
  const truthy = (v) => !(v === false || v === 'false' || v == null || v === 0 || v === '');
  function build(node, scope, out) {
    if (node.nodeType === 3) { out.appendChild(document.createTextNode(interp(node.nodeValue, scope))); return; }
    if (node.nodeType !== 1) return;
    const tag = node.localName;
    if (tag === 'sc-for') {
      const m = ONE.exec(node.getAttribute('list') || '');
      const list = m ? evalExpr(m[1], scope) : [];
      const as = node.getAttribute('as') || 'item';
      (list || []).forEach((item, i) => {
        const s = Object.create(scope); s[as] = item; s.$index = i;
        node.childNodes.forEach((c) => build(c, s, out));
      });
      return;
    }
    if (tag === 'sc-if') {
      const m = ONE.exec(node.getAttribute('value') || '');
      if (truthy(m ? evalExpr(m[1], scope) : node.getAttribute('value'))) node.childNodes.forEach((c) => build(c, scope, out));
      return;
    }
    const ns = node.namespaceURI;
    const el = ns && ns !== 'http://www.w3.org/1999/xhtml' ? document.createElementNS(ns, tag) : document.createElement(tag);
    for (const a of node.attributes) {
      if (a.name.startsWith('hint-')) continue;
      const m = ONE.exec(a.value);
      if (/^on[a-z]/i.test(a.name)) {
        const fn = m ? evalExpr(m[1], scope) : null;
        if (typeof fn === 'function') el.addEventListener(a.name.slice(2).toLowerCase(), fn);
        continue;
      }
      if (m) {
        const v = evalExpr(m[1], scope);
        if (v === false || v == null) continue;
        el.setAttribute(a.name, v === true ? '' : String(v));
      } else el.setAttribute(a.name, interp(a.value, scope));
    }
    const src = tag === 'template' ? node.content : node;
    src.childNodes.forEach((c) => build(c, scope, el));
    out.appendChild(el);
  }
  function render() {
    const vals = comp && comp.renderVals ? comp.renderVals() : {};
    const frag = document.createDocumentFragment();
    tplRoot.childNodes.forEach((c) => build(c, Object.assign(Object.create(null), vals), frag));
    mount.replaceChildren(frag);
  }
  document.addEventListener('DOMContentLoaded', () => {
    const root = document.querySelector('x-dc');
    if (!root) return;
    const helmet = root.querySelector('helmet');
    if (helmet) { [...helmet.childNodes].forEach((n) => document.head.appendChild(n)); helmet.remove(); }
    tplRoot = document.createElement('div');
    [...root.childNodes].forEach((n) => tplRoot.appendChild(n));
    mount = root;
    const script = document.querySelector('script[type="text/x-dc"]');
    const props = {};
    if (script) {
      const defs = JSON.parse(script.getAttribute('data-props') || '{}');
      for (const [k, d] of Object.entries(defs)) if (!k.startsWith('$') && d && 'default' in d) props[k] = d.default;
      const Component = new Function(script.textContent + '\nreturn Component;')();
      comp = new Component(props);
      const m = /state=([^&]+)/.exec(decodeURIComponent(location.hash));
      if (m) Object.assign(comp.state, JSON.parse(m[1]));
    }
    render();
  });
})();
