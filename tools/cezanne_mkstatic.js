// Expand a .dc.html artboard into static HTML: run renderVals(), fill {{ }}, expand sc-for / sc-if.
const fs = require('fs');
const [,, src, out, lang, variant] = process.argv;
const html = fs.readFileSync(src, 'utf8');
const tpl = html.slice(html.indexOf('<x-dc'), html.indexOf('</x-dc>'));
const body = tpl.slice(tpl.indexOf('</helmet>') + 9);
const style = (html.match(/<style>[\s\S]*?<\/style>/) || [''])[0];
const script = html.match(/data-dc-script[^>]*>([\s\S]*?)<\/script>/)[1];
global.window = { localStorage: { getItem: () => lang, setItem: () => {} } };
class DCLogic { constructor(p) { this.props = p; } setState(s) { Object.assign(this.state, s); } }
const Component = eval('(function(DCLogic){' + script + '; return Component;})')(DCLogic);
const c = new Component({ language: lang });
c.state.now = Date.UTC(2026, 11, 2, 19, 53);
if (variant) { c.state.sel = 2; c.renderVals().toggleAway(); c.state.rooms[2].on = false; c.state.rooms[2] = c.evaluate(c.state.rooms[2]); }
const v = c.renderVals();
const get = (scope, expr) => expr.trim().split('.').reduce((o, k) => (o == null ? o : o[k]), scope);
const fill = (s, scope) => s.replace(/\{\{([^}]*)\}\}/g, (m, e) => { const x = get(scope, e); return typeof x === 'function' ? '' : x == null ? '' : String(x).replace(/"/g, '&quot;'); });
const ifs = (s, scope) => s.replace(/<sc-if value="\{\{([^}]*)\}\}"[^>]*>([\s\S]*?)<\/sc-if>/g, (m, e, inner) => (get(scope, e) ? inner : ''));
let b = body.replace(/<sc-for list="\{\{([^}]*)\}\}" as="(\w+)"[^>]*>([\s\S]*?)<\/sc-for>/g, (m, e, as, inner) =>
  get(v, e).map((item) => fill(ifs(inner, Object.assign({}, v, { [as]: item })), Object.assign({}, v, { [as]: item }))).join(''));
b = fill(ifs(b, v), v);
fs.writeFileSync(out, `<!DOCTYPE html><html><head><meta charset="utf-8">${style}</head><body>${b}</body></html>`);
