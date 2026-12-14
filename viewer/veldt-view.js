// Shared drawing code for the Veldt replay page and the live page.
// Plain script (no modules) so the replay can be inlined into one HTML file.
'use strict';

const VV = (() => {
  const css = name => getComputedStyle(document.body).getPropertyValue(name).trim();
  const hsl = (h, s, l, a = 1) => `hsla(${h}, ${s}%, ${l}%, ${a})`;
  const DRAW_SCALE = 2;   // creatures drawn larger than life at full-map zoom
  const ZOOM = 3.5;

  // ---- Frames -------------------------------------------------------------
  // A raw frame is {t, c: flat ints, f: flat ints, p: flat ints}. decode()
  // turns it into objects using the field list from the world meta.
  function fieldIndex(meta) { const F = {}; meta.creature_fields.forEach((n, i) => F[n] = i); return F; }

  function decode(raw, meta) {
    const F = meta._F || (meta._F = fieldIndex(meta)), stride = meta.creature_fields.length;
    const creatures = [];
    for (let o = 0; o < raw.c.length; o += stride) {
      const g = n => raw.c[o + F[n]];
      creatures.push({
        id: g('id'), x: g('x10') / 10, y: g('y10') / 10, h: g('heading100') / 100, r: g('radius100') / 100,
        hue: g('hue'), energy: g('energy_pct') / 100, gen: g('generation'), flags: g('flags'),
        age: g('age_days100') / 100, eaten: g('food_eaten'), children: g('children'), hidden: g('hidden'), links: F.links != null ? g('links') : null,
        vision: g('vision10') / 10, speed: g('speed10') / 10, turn: g('turn100') / 100, parent: g('parent'), parent2: F.parent2 != null ? g('parent2') : 0, mates: F.mates != null ? g('mates') : 0,
        health: F.health_pct != null ? g('health_pct') / 100 : 1, pain: F.pain100 != null ? g('pain100') / 100 : 0,
        body: F.hydration_pct != null ? { hyd: g('hydration_pct') / 100, temp: g('temp100') / 100, fat: g('fat_pct') / 100,
          stamina: g('stamina_pct') / 100, coat: g('coat100') / 100, diet: g('diet100') / 100, species: g('species'), held: g('held_kind') } : null,
        family: F.family != null ? g('family') : 0,
        plasticity: F.plasticity100 != null ? g('plasticity100') / 100 : null, learned: F.learned1000 != null ? g('learned1000') / 1000 : 0,
        fov: F.fov100 != null ? g('fov100') / 100 : null, sight: F.sight10 != null ? g('sight10') / 10 : null,
        memory: F.memory100 != null ? g('memory100') / 100 : null, slow: F.slow_pct != null ? g('slow_pct') / 100 : null,
        pitch: F.pitch100 != null ? g('pitch100') / 100 : 0.5,
        tone: F.tone100 != null ? g('tone100') / 100 : 0,
        worn: F.worn_kind != null ? g('worn_kind') : -1,
        wetness: F.wetness100 != null ? g('wetness100') / 100 : 0,
        torpor: F.torpor100 != null ? g('torpor100') / 100 : 0,
      });
    }
    const wolves = [];
    if (raw.w && meta.wolf_fields) {
      const W = meta._W || (meta._W = Object.fromEntries(meta.wolf_fields.map((n, i) => [n, i]))), ws = meta.wolf_fields.length;
      for (let o = 0; o < raw.w.length; o += ws) {
        const g = n => raw.w[o + W[n]];
        wolves.push({ id: g('id'), x: g('x10') / 10, y: g('y10') / 10, h: g('heading100') / 100, energy: g('energy_pct') / 100,
          health: g('health_pct') / 100, gen: g('generation'), kills: g('kills'), bit: g('bit'), pain: g('pain100') / 100, age: g('age_days100') / 100 });
      }
    }
    const food = [];
    for (let i = 0; i < raw.f.length; i += 2) food.push([raw.f[i] / 10, raw.f[i + 1] / 10]);
    const meat = [];
    for (let i = 0; raw.fm && i < raw.fm.length; i += 2) meat.push([raw.fm[i] / 10, raw.fm[i + 1] / 10]);
    const cooked = [];
    for (let i = 0; raw.fc && i < raw.fc.length; i += 2) cooked.push([raw.fc[i] / 10, raw.fc[i + 1] / 10]);
    // Fire (v14): ground fuel, flames, hot objects, burning trees.
    const fire = raw.fn ? { n: raw.fn, fuel: raw.fu, flame: raw.fl || null, hot: [], trees: [] } : null;
    if (fire) {
      for (let i = 0; raw.fo && i < raw.fo.length; i += 4) fire.hot.push({ x: raw.fo[i] / 10, y: raw.fo[i + 1] / 10, heat: raw.fo[i + 2] / 100, burning: raw.fo[i + 3] });
      for (let i = 0; raw.tf && i < raw.tf.length; i += 3) fire.trees.push({ x: raw.tf[i] / 10, y: raw.tf[i + 1] / 10, r: raw.tf[i + 2] / 10 });
    }
    const objects = [];
    for (let i = 0; raw.o && i < raw.o.length; i += 5) objects.push({ kind: raw.o[i], x: raw.o[i + 1] / 10, y: raw.o[i + 2] / 10, held: raw.o[i + 3], style: raw.o[i + 4] || 0 });
    const trees = [];
    for (let i = 0; raw.tr && i < raw.tr.length; i += 5) trees.push({ kind: raw.tr[i], x: raw.tr[i + 1] / 10, y: raw.tr[i + 2] / 10, r: raw.tr[i + 3] / 10, hanging: raw.tr[i + 4] });
    const ponds = [];
    for (let i = 0; raw.wp && i < raw.wp.length; i += 3) ponds.push([raw.wp[i] / 10, raw.wp[i + 1] / 10, raw.wp[i + 2] / 10]);
    const light = raw.s && raw.s.length > 4 ? raw.s[4] / 100 : 1;
    const species = raw.s && raw.s.length > 5 ? raw.s[5] : null;
    const patches = [];
    for (let i = 0; i < raw.p.length; i += 3) patches.push([raw.p[i] / 10, raw.p[i + 1] / 10, raw.p[i + 2] / 100]);
    const grazers = [];
    for (let o = 0; raw.g && o < raw.g.length; o += 6) {
      grazers.push({ id: raw.g[o], x: raw.g[o + 1] / 10, y: raw.g[o + 2] / 10, h: raw.g[o + 3] / 100, energy: raw.g[o + 4] / 100, flags: raw.g[o + 5] });
    }
    let season = null;
    if (raw.s && meta.seasons) {
      const days = raw.t / (meta.ticks_per_second * meta.seconds_per_day);
      const phase = ((days / meta.year_days) % 1 + 1) % 1;
      season = { warmth: raw.s[0] / 100, event: raw.s[1], year: raw.s[2], rate: raw.s[3] / 10, phase };
    }
    const soil = raw.sn ? { n: raw.sn, m: raw.sm, f: raw.sf } : null;
    const wind = raw.wd ? [raw.wd[0] / 100, raw.wd[1] / 100] : null;
    const rain = raw.rn != null ? raw.rn / 100 : 0;
    const trampling = raw.tn ? { n: raw.tn, g: raw.tp } : null;
    return { t: raw.t, soil, wind, rain, trampling, creatures, wolves, grazers, food, meat, cooked, fire, objects, trees, ponds, light, species, patches, season };
  }

  // Blend two decoded frames for smooth motion. Creatures present in both
  // glide; newcomers appear and the dead vanish at the newer frame.
  function blend(a, b, k) {
    if (!a || k >= 1) return b;
    const prev = new Map(a.creatures.map(c => [c.id, c]));
    const creatures = b.creatures.map(c => {
      const p = prev.get(c.id); if (!p) return c;
      let dh = c.h - p.h; while (dh > Math.PI) dh -= 2 * Math.PI; while (dh < -Math.PI) dh += 2 * Math.PI;
      return { ...c, x: p.x + (c.x - p.x) * k, y: p.y + (c.y - p.y) * k, h: p.h + dh * k };
    });
    const prevW = new Map(a.wolves.map(w => [w.id, w]));
    const wolves = b.wolves.map(w => {
      const p = prevW.get(w.id); if (!p) return w;
      let dh = w.h - p.h; while (dh > Math.PI) dh -= 2 * Math.PI; while (dh < -Math.PI) dh += 2 * Math.PI;
      return { ...w, x: p.x + (w.x - p.x) * k, y: p.y + (w.y - p.y) * k, h: p.h + dh * k };
    });
    const prevG = new Map((a.grazers || []).map(z => [z.id, z]));
    const grazers = (b.grazers || []).map(z => {
      const p = prevG.get(z.id); if (!p) return z;
      let dh = z.h - p.h; while (dh > Math.PI) dh -= 2 * Math.PI; while (dh < -Math.PI) dh += 2 * Math.PI;
      return { ...z, x: p.x + (z.x - p.x) * k, y: p.y + (z.y - p.y) * k, h: p.h + dh * k };
    });
    return { ...b, creatures, wolves, grazers };
  }

  // Hills: lit from the top left, higher ground paler, with contour lines.
  // Built once per world into an offscreen canvas.
  function reliefImage(meta) {
    if (meta._relief) return meta._relief;
    const n = meta.terrain_n, R = 400, cv = document.createElement('canvas');
    cv.width = cv.height = R;
    const ctx = cv.getContext('2d'), img = ctx.createImageData(R, R);
    const H = (x, y) => {  // bilinear, x and y in 0..1
      const gx = Math.min(n - 1.001, x * (n - 1)), gy = Math.min(n - 1.001, y * (n - 1));
      const i = Math.floor(gx), j = Math.floor(gy), fx = gx - i, fy = gy - j, t = meta.terrain;
      const a = t[j * n + i], b = t[j * n + i + 1], c = t[(j + 1) * n + i], d = t[(j + 1) * n + i + 1];
      return ((a + (b - a) * fx) * (1 - fy) + (c + (d - c) * fx) * fy) / 100;
    };
    for (let y = 0; y < R; y++) for (let x = 0; x < R; x++) {
      const h = H(x / R, y / R), d = 4;
      const shade = (H((x + d) / R, y / R) - H((x - d) / R, y / R)) + (H(x / R, (y + d) / R) - H(x / R, (y - d) / R));
      const lit = Math.max(-1, Math.min(1, -shade * 12));
      const contour = Math.abs(((h * 8) % 1) - 0.5) > 0.47 ? 1 : 0;
      const k = (y * R + x) * 4;
      const v = 255 * (0.5 + 0.5 * lit);
      img.data[k] = v; img.data[k + 1] = v; img.data[k + 2] = v * 0.95;
      img.data[k + 3] = Math.round(255 * (0.05 + 0.13 * h + 0.07 * Math.abs(lit) + 0.08 * contour));
    }
    ctx.putImageData(img, 0, 0);
    meta._relief = cv;
    return cv;
  }

  // Soil: green where the ground is wet and rich, tan where it is dry.
  let soilCache = { key: null, cv: null };
  function soilImage(soil) {
    const key = soil.m + soil.f;
    if (soilCache.key === key) return soilCache.cv;
    const n = soil.n, cv = soilCache.cv || document.createElement('canvas');
    cv.width = cv.height = n;
    const ctx = cv.getContext('2d'), img = ctx.createImageData(n, n);
    for (let i = 0; i < n * n; i++) {
      const m = (soil.m.charCodeAt(i) - 48 + 0.5) / 10, f = (soil.f.charCodeAt(i) - 48 + 0.5) / 10;
      const lush = Math.max(0, Math.min(1, 4 * Math.min(m, 0.6) * Math.min(f, 0.6)));
      const k = i * 4;
      if (m < 0.3) { img.data[k] = 170; img.data[k + 1] = 135; img.data[k + 2] = 70; img.data[k + 3] = Math.round(255 * (0.3 - m) * 1.2); }
      else { img.data[k] = 70; img.data[k + 1] = 150; img.data[k + 2] = 70; img.data[k + 3] = Math.round(255 * 0.22 * lush); }
    }
    ctx.putImageData(img, 0, 0);
    soilCache = { key, cv };
    return cv;
  }

  // Desire paths (v22): warm worn dirt where creatures walk repeatedly.
  let trailCache = { key: null, cv: null };
  function trailImage(tr) {
    if (trailCache.key === tr.g) return trailCache.cv;
    const n = tr.n, cv = trailCache.cv || document.createElement('canvas');
    cv.width = cv.height = n;
    const ctx = cv.getContext('2d'), img = ctx.createImageData(n, n);
    for (let i = 0; i < n * n; i++) {
      const v = (tr.g.charCodeAt(i) - 48) / 9, k = i * 4;
      img.data[k] = 158; img.data[k + 1] = 128; img.data[k + 2] = 92;
      img.data[k + 3] = v > 0.05 ? Math.round(255 * Math.min(0.55, v * 0.6)) : 0;
    }
    ctx.putImageData(img, 0, 0);
    trailCache = { key: tr.g, cv };
    return cv;
  }

  // Burnt ground: ash grey where fire has eaten the grass, fading as it
  // grows back.
  let ashCache = { key: null, cv: null };
  function ashImage(fire) {
    if (ashCache.key === fire.fuel) return ashCache.cv;
    const n = fire.n, cv = ashCache.cv || document.createElement('canvas');
    cv.width = cv.height = n;
    const ctx = cv.getContext('2d'), img = ctx.createImageData(n, n);
    for (let i = 0; i < n * n; i++) {
      const f = (fire.fuel.charCodeAt(i) - 48) / 10, k = i * 4;
      img.data[k] = 58; img.data[k + 1] = 52; img.data[k + 2] = 46;
      img.data[k + 3] = f < 0.3 ? Math.round(255 * (0.3 - f) * 2.2) : 0;
    }
    ctx.putImageData(img, 0, 0);
    ashCache = { key: fire.fuel, cv };
    return cv;
  }

  // Flames: flickering orange cells with a soft glow, drawn after the night
  // shade so a fire lights up the dark.
  function drawFire(ctx, fire, X, Y, S, cell) {
    const t = performance.now() / 120;
    ctx.save();
    ctx.globalCompositeOperation = 'lighter';
    if (fire.flame) {
      const n = fire.n;
      for (let i = 0; i < n * n; i++) {
        const c = fire.flame.charCodeAt(i) - 48;
        if (c <= 0) continue;
        const f = c / 9, gx = i % n, gy = Math.floor(i / n);
        const cx = X((gx + 0.5) * cell), cy = Y((gy + 0.5) * cell);
        const flick = 0.8 + 0.2 * Math.sin(t + i * 1.7);
        const r = cell * S * (0.9 + 0.5 * f) * flick;
        const g = ctx.createRadialGradient(cx, cy, 0, cx, cy, r * 1.4);
        g.addColorStop(0, `hsla(${45 - 20 * f}, 100%, 62%, ${0.75 * f + 0.2})`);
        g.addColorStop(0.5, `hsla(18, 95%, 50%, ${0.35 * f + 0.1})`);
        g.addColorStop(1, 'hsla(10, 90%, 40%, 0)');
        ctx.fillStyle = g; ctx.fillRect(cx - r * 1.4, cy - r * 1.4, r * 2.8, r * 2.8);
      }
    }
    for (const tr of fire.trees) {
      const cx = X(tr.x), cy = Y(tr.y), r = tr.r * S * 1.6 * (0.9 + 0.1 * Math.sin(t * 1.3 + tr.x));
      const g = ctx.createRadialGradient(cx, cy, 0, cx, cy, r);
      g.addColorStop(0, 'hsla(40, 100%, 65%, 0.9)'); g.addColorStop(0.6, 'hsla(15, 95%, 50%, 0.45)'); g.addColorStop(1, 'hsla(10, 90%, 40%, 0)');
      ctx.fillStyle = g; ctx.fillRect(cx - r, cy - r, 2 * r, 2 * r);
    }
    for (const o of fire.hot) {
      const cx = X(o.x), cy = Y(o.y);
      const r = Math.max(4, (o.burning ? 1.4 : 0.8) * S) * (o.burning ? 0.85 + 0.15 * Math.sin(t * 2 + o.x * 3) : 1);
      const g = ctx.createRadialGradient(cx, cy, 0, cx, cy, r);
      g.addColorStop(0, o.burning ? 'hsla(42, 100%, 65%, 0.95)' : `hsla(14, 90%, 50%, ${0.7 * o.heat})`);
      g.addColorStop(1, 'hsla(10, 90%, 40%, 0)');
      ctx.fillStyle = g; ctx.fillRect(cx - r, cy - r, 2 * r, 2 * r);
    }
    ctx.restore();
  }

  // Loose objects: 0 stone, 1 branch, 2 fruit, 3 nut, 4 pelt, 5 fibre,
  // 6 carcass, 7 meat chunk, 8 tuber. style bits: 1 sharp, 2 cured, 4 cooked.
  function drawObject(ctx, x, y, kind, r, angle = 0, style = 0) {
    ctx.save(); ctx.translate(x, y); ctx.rotate(angle);
    if (kind === 0) {
      ctx.beginPath(); ctx.ellipse(0, 0, r * 1.1, r * 0.85, 0, 0, Math.PI * 2);
      ctx.fillStyle = (style & 1) ? 'hsl(205, 14%, 68%)' : 'hsl(30, 6%, 62%)'; ctx.fill();
      ctx.lineWidth = Math.max(1, r * 0.2); ctx.strokeStyle = 'hsl(30, 6%, 35%)'; ctx.stroke();
      if (style & 1) { ctx.beginPath(); ctx.moveTo(r * 0.3, -r * 0.4); ctx.lineTo(r * 1.0, 0); ctx.lineTo(r * 0.3, r * 0.4); ctx.strokeStyle = 'rgba(255,255,255,0.85)'; ctx.lineWidth = Math.max(1, r * 0.16); ctx.stroke(); }
    } else if (kind === 1) {
      ctx.beginPath(); ctx.moveTo(-r * 1.8, 0); ctx.lineTo(r * 1.8, 0); ctx.moveTo(r * 0.4, 0); ctx.lineTo(r * 1.1, -r * 0.8);
      ctx.strokeStyle = 'hsl(28, 45%, 30%)'; ctx.lineWidth = Math.max(2, r * 0.45); ctx.lineCap = 'round'; ctx.stroke();
      if (style & 1) { ctx.beginPath(); ctx.moveTo(r * 1.3, -r * 0.25); ctx.lineTo(r * 2.1, 0); ctx.lineTo(r * 1.3, r * 0.25); ctx.fillStyle = 'hsl(42, 45%, 80%)'; ctx.fill(); }
    } else if (kind === 4) {
      ctx.beginPath();
      for (let k = 0; k < 7; ++k) {
        const a = k / 7 * Math.PI * 2, rr = r * (k % 2 ? 0.95 : 1.25);
        k ? ctx.lineTo(Math.cos(a) * rr * 1.15, Math.sin(a) * rr * 0.85) : ctx.moveTo(Math.cos(a) * rr * 1.15, Math.sin(a) * rr * 0.85);
      }
      ctx.closePath(); ctx.fillStyle = 'hsl(25, 45%, 40%)'; ctx.fill();
      ctx.lineWidth = Math.max(1, r * 0.15); ctx.strokeStyle = 'hsl(30, 35%, 65%)'; ctx.stroke();
    } else if (kind === 5) {
      ctx.strokeStyle = 'hsl(48, 55%, 72%)'; ctx.lineWidth = Math.max(1, r * 0.2); ctx.lineCap = 'round';
      for (let k = -1; k <= 1; ++k) { ctx.beginPath(); ctx.moveTo(-r * 0.8, k * r * 0.35); ctx.quadraticCurveTo(0, k * r * 0.35 - r * 0.4, r * 0.8, k * r * 0.25); ctx.stroke(); }
    } else if (kind === 6) {
      ctx.beginPath(); ctx.ellipse(0, 0, r * 1.65, r * 1.1, 0, 0, Math.PI * 2);
      ctx.fillStyle = (style & 4) ? 'hsl(24, 55%, 36%)' : 'hsl(352, 52%, 34%)'; ctx.fill();
      ctx.lineWidth = Math.max(1.2, r * 0.2); ctx.strokeStyle = 'hsl(350, 30%, 20%)'; ctx.stroke();
      ctx.beginPath(); ctx.moveTo(-r * 0.7, -r * 0.3); ctx.lineTo(r * 0.7, r * 0.3);
      ctx.strokeStyle = 'hsl(38, 35%, 82%)'; ctx.lineWidth = Math.max(1, r * 0.22); ctx.stroke();
    } else if (kind === 7) {
      ctx.beginPath(); ctx.ellipse(0, 0, r * 0.95, r * 0.7, 0, 0, Math.PI * 2);
      ctx.fillStyle = (style & 6) ? 'hsl(26, 65%, 38%)' : 'hsl(355, 65%, 44%)'; ctx.fill();
      ctx.lineWidth = Math.max(1, r * 0.16); ctx.strokeStyle = (style & 2) ? 'hsl(38, 65%, 65%)' : 'hsl(350, 40%, 24%)'; ctx.stroke();
    } else if (kind === 8) {
      ctx.beginPath(); ctx.ellipse(0, 0, r * 0.95, r * 0.62, 0.3, 0, Math.PI * 2);
      ctx.fillStyle = (style & 4) ? 'hsl(34, 65%, 46%)' : 'hsl(32, 42%, 44%)'; ctx.fill();
      ctx.lineWidth = Math.max(1, r * 0.15); ctx.strokeStyle = 'hsl(28, 35%, 24%)'; ctx.stroke();
    } else if (kind === 3) {
      ctx.beginPath(); ctx.ellipse(0, 0, r * 0.8, r * 0.65, 0, 0, Math.PI * 2); ctx.fillStyle = 'hsl(30, 45%, 38%)'; ctx.fill();
      ctx.lineWidth = Math.max(1, r * 0.18); ctx.strokeStyle = 'hsl(30, 40%, 22%)'; ctx.stroke();
      ctx.beginPath(); ctx.moveTo(-r * 0.5, 0); ctx.lineTo(r * 0.5, 0); ctx.strokeStyle = 'hsl(35, 40%, 58%)'; ctx.lineWidth = Math.max(1, r * 0.12); ctx.stroke();
    } else {
      ctx.beginPath(); ctx.arc(0, 0, r * 0.9, 0, Math.PI * 2); ctx.fillStyle = (style & 6) ? 'hsl(28, 72%, 46%)' : 'hsl(12, 75%, 52%)'; ctx.fill();
      ctx.beginPath(); ctx.arc(-r * 0.3, -r * 0.3, r * 0.25, 0, Math.PI * 2); ctx.fillStyle = 'hsla(40, 90%, 85%, 0.8)'; ctx.fill();
    }
    ctx.restore();
  }

  // A tree seen from above: a leafy canopy, with ripe fruit (red) or nuts
  // still on the branches (tan) dotted on top.
  function drawTree(ctx, x, y, r, kind, hanging, dot) {
    ctx.save(); ctx.translate(x, y);
    ctx.globalAlpha = 0.75;
    for (const [dx, dy, k] of [[-0.35, -0.2, 0.7], [0.35, -0.15, 0.7], [0, 0.35, 0.7], [0, 0, 0.85]]) {
      ctx.beginPath(); ctx.arc(dx * r, dy * r, k * r, 0, Math.PI * 2);
      ctx.fillStyle = kind === 1 ? 'hsl(80, 30%, 42%)' : 'hsl(125, 40%, 42%)'; ctx.fill();
    }
    ctx.globalAlpha = 1;
    ctx.beginPath(); ctx.arc(0, 0, r, 0, Math.PI * 2); ctx.strokeStyle = 'hsla(60, 40%, 85%, 0.7)'; ctx.lineWidth = 1.5; ctx.stroke();
    const n = kind === 1 ? 4 : hanging;
    for (let i = 0; i < n; i++) {
      const a = i * 2.4 + 0.5, d = r * (0.3 + 0.4 * ((i * 37) % 10) / 10);
      ctx.beginPath(); ctx.arc(Math.cos(a) * d, Math.sin(a) * d, Math.max(2, dot * 0.45), 0, Math.PI * 2);
      ctx.fillStyle = kind === 1 ? 'hsl(35, 45%, 55%)' : 'hsl(8, 75%, 52%)'; ctx.fill();
    }
    ctx.restore();
  }

  // A grazer: small tan oval with a darker head and a white tail tuft.
  function drawGrazer(ctx, x, y, h, r, opts = {}) {
    ctx.save(); ctx.translate(x, y); ctx.rotate(h);
    ctx.beginPath(); ctx.ellipse(0, 0, r * 1.3, r * 0.8, 0, 0, Math.PI * 2);
    ctx.fillStyle = opts.hurt ? 'hsl(8, 60%, 55%)' : 'hsl(32, 55%, 62%)'; ctx.fill();
    ctx.lineWidth = Math.max(1, r * 0.15); ctx.strokeStyle = 'hsl(30, 35%, 30%)'; ctx.stroke();
    ctx.beginPath(); ctx.arc(r * 1.25, 0, r * 0.5, 0, Math.PI * 2); ctx.fillStyle = 'hsl(30, 40%, 40%)'; ctx.fill();
    ctx.beginPath(); ctx.arc(-r * 1.35, 0, r * 0.35, 0, Math.PI * 2); ctx.fillStyle = 'hsl(40, 30%, 95%)'; ctx.fill();
    ctx.restore();
  }

  // A wolf: long grey body, pointed snout, two ears. Red flash when it bites,
  // a red ring when it is being bitten.
  function drawWolf(ctx, x, y, h, r, opts = {}) {
    const { bit = false, pain = 0, health = 1 } = opts;
    ctx.save(); ctx.translate(x, y); ctx.rotate(h);
    if (bit) { ctx.beginPath(); ctx.arc(r * 1.2, 0, r * 1.2, 0, Math.PI * 2); ctx.fillStyle = 'hsla(5, 75%, 50%, 0.35)'; ctx.fill(); }
    ctx.beginPath();
    ctx.moveTo(r * 1.9, 0);
    ctx.lineTo(r * 0.9, r * 0.45);
    ctx.quadraticCurveTo(-r * 0.4, r * 0.75, -r * 1.3, r * 0.35);
    ctx.lineTo(-r * 2.0, 0);   // tail
    ctx.lineTo(-r * 1.3, -r * 0.35);
    ctx.quadraticCurveTo(-r * 0.4, -r * 0.75, r * 0.9, -r * 0.45);
    ctx.closePath();
    ctx.fillStyle = `hsl(25, 8%, ${28 + 22 * health}%)`; ctx.fill();
    ctx.lineWidth = Math.max(1.5, r * 0.14); ctx.strokeStyle = 'hsl(25, 10%, 15%)'; ctx.stroke();
    for (const s of [-1, 1]) { ctx.beginPath(); ctx.moveTo(r * 0.75, s * r * 0.3); ctx.lineTo(r * 0.55, s * r * 0.75); ctx.lineTo(r * 0.35, s * r * 0.3); ctx.fillStyle = 'hsl(25, 10%, 22%)'; ctx.fill(); }
    ctx.beginPath(); ctx.arc(r * 1.2, 0, r * 0.13, 0, Math.PI * 2); ctx.fillStyle = 'hsl(45, 90%, 60%)'; ctx.fill();
    if (pain > 0.3) { ctx.beginPath(); ctx.arc(0, 0, r * 2.2, 0, Math.PI * 2); ctx.strokeStyle = `hsla(5, 80%, 50%, ${pain})`; ctx.lineWidth = 3; ctx.stroke(); }
    ctx.restore();
  }

  // ---- Map ------------------------------------------------------------------
  function drawBody(ctx, x, y, h, r, hue, opts = {}) {
    const { energy = 1, biting = false, resting = false, ate = false } = opts;
    ctx.save(); ctx.translate(x, y); ctx.rotate(h);
    if (ate) { ctx.beginPath(); ctx.arc(0, 0, r * 2.1, 0, Math.PI * 2); ctx.fillStyle = hsl(95, 50, 50, 0.35); ctx.fill(); }
    ctx.beginPath();
    if (biting) { ctx.moveTo(r * 1.55, -r * 0.35); ctx.lineTo(r * 0.75, 0); ctx.lineTo(r * 1.55, r * 0.35); }
    else ctx.moveTo(r * 1.6, 0);
    ctx.quadraticCurveTo(r * 0.7, r * 0.95, -r * 0.3, r * 0.9);
    ctx.arc(-r * 0.3, 0, r * 0.9, Math.PI / 2, -Math.PI / 2);
    ctx.quadraticCurveTo(r * 0.7, -r * 0.95, biting ? r * 1.55 : r * 1.6, biting ? -r * 0.35 : 0);
    ctx.closePath();
    ctx.globalAlpha = resting ? 0.45 : 1;
    ctx.fillStyle = hsl(hue, 50, 40 + 25 * Math.min(1, energy)); ctx.fill();
    ctx.lineWidth = Math.max(1, r * 0.18); ctx.strokeStyle = hsl(hue, 55, 28);
    if (resting) ctx.setLineDash([r * 0.4, r * 0.3]);
    ctx.stroke(); ctx.setLineDash([]);
    ctx.beginPath(); ctx.arc(r * 0.6, 0, r * 0.18, 0, Math.PI * 2); ctx.fillStyle = hsl(hue, 30, 12); ctx.fill();
    ctx.restore();
  }

  // Draws one decoded frame. Returns the view transform for hit testing.
  function drawWorld(cv, fr, meta, opts = {}) {
    const { selectedId = null, zoomed = false, trail = [] } = opts;
    const ctx = cv.getContext('2d');
    const base = cv.width / meta.world_size;
    const sel = selectedId != null ? fr.creatures.find(c => c.id === selectedId) : null;
    const Z = zoomed && sel ? ZOOM : 1, S = base * Z;
    const ox = Z > 1 ? cv.width / 2 - sel.x * S : 0, oy = Z > 1 ? cv.height / 2 - sel.y * S : 0;
    const X = v => ox + v * S, Y = v => oy + v * S;

    ctx.fillStyle = css('--ground'); ctx.fillRect(0, 0, cv.width, cv.height);
    if (fr.soil && opts.soil !== false) {
      ctx.imageSmoothingEnabled = true;
      ctx.drawImage(soilImage(fr.soil), X(0), Y(0), meta.world_size * S, meta.world_size * S);
    }
    if (meta.terrain) {
      const relief = reliefImage(meta);
      ctx.imageSmoothingEnabled = true;
      ctx.drawImage(relief, X(0), Y(0), meta.world_size * S, meta.world_size * S);
    }
    // Season tint: frosty in winter, parched in a drought summer.
    if (fr.season) {
      const w = fr.season.warmth;
      if (w < 0) { ctx.fillStyle = `rgba(205, 225, 255, ${(fr.season.event === 2 ? 0.4 : 0.25) * -w})`; ctx.fillRect(0, 0, cv.width, cv.height); }
      if (w > 0 && fr.season.event === 1) { ctx.fillStyle = `rgba(214, 170, 90, ${0.3 * w})`; ctx.fillRect(0, 0, cv.width, cv.height); }
    }
    ctx.strokeStyle = css('--line'); ctx.lineWidth = 4; ctx.strokeRect(X(0), Y(0), meta.world_size * S, meta.world_size * S);

    for (const [px, py, rich] of fr.patches) {
      ctx.beginPath(); ctx.arc(X(px), Y(py), meta.patch_radius * S, 0, Math.PI * 2);
      ctx.fillStyle = css('--patch'); ctx.globalAlpha = 0.25 + 0.45 * rich; ctx.fill();
    }
    ctx.globalAlpha = 1;
    for (const [px, py, r] of fr.ponds || []) {
      ctx.beginPath(); ctx.arc(X(px), Y(py), (r + 0.8) * S, 0, Math.PI * 2); ctx.fillStyle = 'hsl(85, 25%, 42%)'; ctx.fill();
      ctx.beginPath(); ctx.arc(X(px), Y(py), r * S, 0, Math.PI * 2);
      const g = ctx.createRadialGradient(X(px), Y(py), 0, X(px), Y(py), r * S);
      g.addColorStop(0, 'hsl(205, 55%, 32%)'); g.addColorStop(1, 'hsl(195, 50%, 48%)');
      ctx.fillStyle = g; ctx.fill();
    }

    if (fr.trampling) {
      ctx.imageSmoothingEnabled = true;
      ctx.drawImage(trailImage(fr.trampling), X(0), Y(0), meta.world_size * S, meta.world_size * S);
    }
    if (fr.fire && fr.fire.fuel) {
      ctx.imageSmoothingEnabled = true;
      ctx.drawImage(ashImage(fr.fire), X(0), Y(0), meta.world_size * S, meta.world_size * S);
    }
    // Natural rocky alcoves / hillside boulders (v22).
    if (meta.boulders && meta.boulders.length) {
      for (let i = 0; i < meta.boulders.length; i += 4) {
        const bx = meta.boulders[i] / 10, by = meta.boulders[i + 1] / 10, br = meta.boulders[i + 2] / 10, ov = meta.boulders[i + 3];
        if (ov) {
          ctx.beginPath(); ctx.arc(X(bx), Y(by), (br + 1.8) * S, 0, Math.PI * 2);
          ctx.fillStyle = 'rgba(28, 26, 24, 0.16)'; ctx.fill();
        }
        ctx.beginPath(); ctx.arc(X(bx), Y(by), br * S, 0, Math.PI * 2);
        ctx.fillStyle = ov ? 'hsl(28, 8%, 36%)' : 'hsl(28, 7%, 45%)'; ctx.fill();
        ctx.lineWidth = Math.max(1.5, 0.18 * S); ctx.strokeStyle = 'hsl(28, 8%, 22%)'; ctx.stroke();
      }
    }

    if (sel) {
      const fov = sel.fov || meta.fov || 2.4;
      ctx.beginPath(); ctx.moveTo(X(sel.x), Y(sel.y));
      ctx.arc(X(sel.x), Y(sel.y), (sel.sight || sel.vision) * S, sel.h - fov / 2, sel.h + fov / 2); ctx.closePath();
      ctx.fillStyle = hsl(sel.hue, 60, 55, 0.13); ctx.fill();
      ctx.strokeStyle = hsl(sel.hue, 60, 40, 0.5); ctx.lineWidth = 2; ctx.stroke();
      if (trail.length > 1) {
        ctx.beginPath(); trail.forEach(([x, y], i) => i ? ctx.lineTo(X(x), Y(y)) : ctx.moveTo(X(x), Y(y)));
        ctx.lineTo(X(sel.x), Y(sel.y));
        ctx.setLineDash([6, 6]); ctx.strokeStyle = hsl(sel.hue, 60, 35, 0.8); ctx.lineWidth = 3; ctx.stroke(); ctx.setLineDash([]);
      }
    }

    ctx.fillStyle = css('--food');
    const fs = Math.max(4, 0.7 * S * (Z > 1 ? 1 : 1.4));
    for (const [fx, fy] of fr.food) { ctx.beginPath(); ctx.arc(X(fx), Y(fy), fs / 2, 0, Math.PI * 2); ctx.fill(); }
    ctx.fillStyle = 'hsl(355, 60%, 42%)';
    for (const [fx, fy] of fr.meat || []) { ctx.beginPath(); ctx.arc(X(fx), Y(fy), fs / 2, 0, Math.PI * 2); ctx.fill(); }
    // Cooked food: golden brown with a dark rim.
    for (const [fx, fy] of fr.cooked || []) {
      ctx.beginPath(); ctx.arc(X(fx), Y(fy), fs / 2, 0, Math.PI * 2); ctx.fillStyle = 'hsl(32, 70%, 45%)'; ctx.fill();
      ctx.lineWidth = 1; ctx.strokeStyle = 'hsl(25, 60%, 20%)'; ctx.stroke();
    }
    const os = Math.max(3, 0.5 * S * (Z > 1 ? 1 : 1.6));
    for (const o of fr.objects || []) if (!o.held) drawObject(ctx, X(o.x), Y(o.y), o.kind, os, (o.x * 7 + o.y * 3) % 6.28, o.style);
    for (const t of fr.trees || []) drawTree(ctx, X(t.x), Y(t.y), t.r * S * (Z > 1 ? 1 : 1.5), t.kind, t.hanging, os * 1.4);

    const scale = Z > 1 ? 1 : DRAW_SCALE;
    // Bodies are drawn at least 5 px for a grown size-1 body; smaller bodies
    // (growing young, small-gened adults) keep their true proportion.
    const bodyPx = c => Math.max(5 * Math.min(1.25, c.r / 0.8), c.r * S * scale);
    // Calls: rings that pulse outward from the caller, styled by pitch (v17).
    // Deep calls (carry far): wide, slow, warm amber rings. Shrill calls
    // (fade fast): tight, quick, thin violet rings. Tone (v18): smooth calls
    // draw solid rings, harsh calls broken, jittery dashed rings.
    const now = performance.now();
    for (const c of fr.creatures) {
      if (!(c.flags & 16)) continue;
      const p = Math.max(0, Math.min(1, c.pitch ?? 0.5));
      const r0 = bodyPx(c), pulse = (now / (900 - 500 * p)) % 1;
      const spread = 4.2 - 3.0 * p, hue = 28 + 242 * p;
      const harsh = Math.max(0, Math.min(1, c.tone ?? 0));  // 0 smooth or neutral .. 1 harsh
      for (const k of [pulse, (pulse + 0.5) % 1]) {
        const rr = r0 * (1.4 + spread * k);
        ctx.beginPath(); ctx.arc(X(c.x), Y(c.y), rr, 0, Math.PI * 2);
        if (harsh > 0.15) {
          const dash = Math.max(2, rr * (0.9 - 0.6 * harsh));
          ctx.setLineDash([dash, dash * (0.3 + 0.7 * harsh)]);
          ctx.lineDashOffset = ((now / 40) % 2 < 1 ? 1 : -1) * dash * 0.5 * harsh;  // pulsed shimmer
        }
        ctx.strokeStyle = `hsla(${hue}, 72%, 48%, ${0.75 * (1 - k)})`; ctx.lineWidth = 2.2 - 1.2 * p; ctx.stroke();
        ctx.setLineDash([]); ctx.lineDashOffset = 0;
      }
    }
    const fams = meta.families && meta.families.length > 1;
    for (const c of fr.creatures) {
      if (fams && c.family) {  // ring in the founding family's colour
        ctx.beginPath(); ctx.arc(X(c.x), Y(c.y), bodyPx(c) * 1.35, 0, Math.PI * 2);
        ctx.strokeStyle = FAMILY_COLORS[c.family - 1]; ctx.lineWidth = 2; ctx.stroke();
      }
      drawBody(ctx, X(c.x), Y(c.y), c.h, bodyPx(c), c.hue,
        { energy: c.energy, biting: c.flags & 2, resting: c.flags & 4, ate: c.flags & 1 });
      if (c.torpor >= 0.45) {
        ctx.beginPath(); ctx.arc(X(c.x), Y(c.y), bodyPx(c) * 1.45, 0, Math.PI * 2);
        ctx.setLineDash([3, 3]); ctx.strokeStyle = 'hsla(215, 65%, 65%, 0.7)'; ctx.lineWidth = 1.6; ctx.stroke(); ctx.setLineDash([]);
      } else if (c.wetness >= 0.35) {
        ctx.beginPath(); ctx.arc(X(c.x), Y(c.y), bodyPx(c) * 1.25, 0, Math.PI * 2);
        ctx.strokeStyle = `hsla(202, 75%, 55%, ${0.45 * c.wetness})`; ctx.lineWidth = 1.8; ctx.stroke();
      }
    }
    for (const z of fr.grazers || []) {
      drawGrazer(ctx, X(z.x), Y(z.y), z.h, Math.max(4, (meta.grazer_radius || 0.6) * S * scale), { hurt: z.flags & 2 });
    }
    for (const w of fr.wolves || []) {
      drawWolf(ctx, X(w.x), Y(w.y), w.h, Math.max(7, (meta.wolf_radius || 1.1) * S * scale), { bit: w.bit, pain: w.pain, health: w.health });
    }
    // Something worn (v20): a cloak ring in the colour of what it is.
    for (const c of fr.creatures) {
      if (c.worn == null || c.worn < 0) continue;
      ctx.beginPath(); ctx.arc(X(c.x), Y(c.y), bodyPx(c) * 1.15, 0, Math.PI * 2);
      ctx.strokeStyle = c.worn === 4 ? 'hsl(25, 50%, 38%)' : c.worn === 5 ? 'hsl(48, 60%, 70%)' : 'hsl(30, 6%, 55%)';
      ctx.lineWidth = Math.max(2, bodyPx(c) * 0.45); ctx.stroke();
    }
    for (const c of fr.creatures) {
      if (!c.body || c.body.held < 0) continue;
      const r = bodyPx(c);
      drawObject(ctx, X(c.x) + Math.cos(c.h) * r * 1.7, Y(c.y) + Math.sin(c.h) * r * 1.7, c.body.held, os, c.h);
    }
    // Night: the map darkens.
    if (fr.light != null && fr.light < 1) {
      ctx.fillStyle = `rgba(12, 18, 48, ${0.5 * (1 - fr.light)})`; ctx.fillRect(0, 0, cv.width, cv.height);
    }
    // Rainstorm overlay (v22).
    if (fr.rain > 0.05) {
      ctx.save();
      ctx.fillStyle = `rgba(60, 95, 135, ${0.14 * fr.rain})`; ctx.fillRect(0, 0, cv.width, cv.height);
      const t = performance.now() * 0.25;
      const drops = Math.round(65 * fr.rain);
      ctx.strokeStyle = `rgba(185, 215, 245, ${0.38 * fr.rain})`; ctx.lineWidth = 1.4;
      for (let i = 0; i < drops; ++i) {
        const rx = ((i * 197 + t * 0.4) % cv.width);
        const ry = ((i * 311 + t * 2.2) % cv.height);
        ctx.beginPath(); ctx.moveTo(rx, ry); ctx.lineTo(rx - 5, ry + 14); ctx.stroke();
      }
      ctx.restore();
    }
    // Fire glows on top, by night as by day. A creature holding a burning
    // branch carries a little flame at its mouth.
    if (fr.fire) {
      drawFire(ctx, fr.fire, X, Y, S, meta.world_size / fr.fire.n);
      ctx.save(); ctx.globalCompositeOperation = 'lighter';
      for (const c of fr.creatures) {
        if (!(c.flags & 128)) continue;
        const r = bodyPx(c), mx = X(c.x) + Math.cos(c.h) * r * 2.2, my = Y(c.y) + Math.sin(c.h) * r * 2.2;
        const g = ctx.createRadialGradient(mx, my, 0, mx, my, r * 1.3);
        g.addColorStop(0, 'hsla(45, 100%, 70%, 0.95)'); g.addColorStop(1, 'hsla(15, 95%, 50%, 0)');
        ctx.fillStyle = g; ctx.fillRect(mx - r * 1.3, my - r * 1.3, r * 2.6, r * 2.6);
      }
      ctx.restore();
    }
    // Wind: an arrow in the top right corner, longer when stronger.
    if (fr.wind) {
      const [wx, wy] = fr.wind, len = Math.hypot(wx, wy);
      const u = cv.width / 480, R = 22 * u, cx = cv.width - R - 10 * u, cy = R + 10 * u;
      ctx.beginPath(); ctx.arc(cx, cy, R, 0, Math.PI * 2); ctx.fillStyle = 'rgba(0, 0, 0, 0.35)'; ctx.fill();
      if (len > 0.02) {
        const ux = wx / len, uy = wy / len, L = (6 + 14 * Math.min(1, len)) * u;
        ctx.beginPath(); ctx.moveTo(cx - ux * L, cy - uy * L); ctx.lineTo(cx + ux * L, cy + uy * L);
        ctx.strokeStyle = 'rgba(235, 240, 255, 0.9)'; ctx.lineWidth = 2.5 * u; ctx.lineCap = 'round'; ctx.stroke();
        const h = 7 * u, w = 5 * u;
        ctx.beginPath(); ctx.moveTo(cx + ux * L, cy + uy * L);
        ctx.lineTo(cx + ux * (L - h) - uy * w, cy + uy * (L - h) + ux * w); ctx.lineTo(cx + ux * (L - h) + uy * w, cy + uy * (L - h) - ux * w);
        ctx.closePath(); ctx.fillStyle = 'rgba(235, 240, 255, 0.9)'; ctx.fill();
      }
      ctx.font = `600 ${Math.round(9 * u)}px system-ui, sans-serif`; ctx.textAlign = 'center'; ctx.fillStyle = 'rgba(235, 240, 255, 0.85)';
      ctx.fillText('wind', cx, cy + R - 4 * u);
    }
    // Creatures that are hurt get a small red health bar.
    for (const c of fr.creatures) {
      if (c.health >= 0.98) continue;
      const r = bodyPx(c), bx = X(c.x) - r, by = Y(c.y) - r * 1.6;
      ctx.fillStyle = 'hsla(5, 70%, 45%, 0.35)'; ctx.fillRect(bx, by, 2 * r, Math.max(2, r * 0.25));
      ctx.fillStyle = 'hsl(5, 75%, 48%)'; ctx.fillRect(bx, by, 2 * r * Math.max(0, c.health), Math.max(2, r * 0.25));
    }
    if (sel) {
      ctx.beginPath(); ctx.arc(X(sel.x), Y(sel.y), bodyPx(sel) * 2.4, 0, Math.PI * 2);
      ctx.strokeStyle = css('--ink'); ctx.lineWidth = 3; ctx.stroke();
    }
    return { S, ox, oy, Z, sel };
  }

  // Id of the creature nearest a click, or null.
  function pick(cv, e, fr, view) {
    const rect = cv.getBoundingClientRect();
    const px = (e.clientX - rect.left) / rect.width * cv.width, py = (e.clientY - rect.top) / rect.height * cv.height;
    const wx = (px - view.ox) / view.S, wy = (py - view.oy) / view.S;
    let best = null, bd = (view.Z > 1 ? 3 : 6) ** 2;
    for (const c of fr.creatures) { const d = (c.x - wx) ** 2 + (c.y - wy) ** 2; if (d < bd) { bd = d; best = c.id; } }
    return best;
  }

  // ---- Inspector -----------------------------------------------------------
  function describe(c, meta) {
    const parts = [];
    if (c.flags & 256) parts.push('in the flames');
    else if (c.pain > 0.3) parts.push('hurt');
    if (c.flags & 128) parts.push('carrying a burning branch');
    if (c.flags & 32) parts.push('drinking');
    else if (c.flags & 64) parts.push('wading in water');
    const KINDS = ['stone', 'branch', 'fruit', 'nut', 'pelt', 'tuft of fibre', 'carcass', 'meat chunk', 'tuber'];
    if (c.body && c.body.held >= 0) parts.push(`carrying a ${KINDS[c.body.held] || 'thing'}`);
    if (c.worn >= 0) parts.push(c.worn === 4 || c.worn === 5 ? `wearing a ${KINDS[c.worn]}` : `with a ${KINDS[c.worn]} on its back`);
    if (c.torpor >= 0.45) parts.push('in deep winter rest (torpor)');
    else if (c.wetness >= 0.4) parts.push('soaked');
    if (c.flags & 1) parts.push('just ate a pellet');
    if (c.flags & 4) parts.push('resting to save energy');
    else if (c.speed > 0.5) parts.push(Math.abs(c.turn) > 0.3 ? `moving and turning ${c.turn > 0 ? 'right' : 'left'}` : 'moving straight ahead');
    else if (c.speed < -0.2) parts.push('backing up');
    else parts.push(Math.abs(c.turn) > 0.3 ? `turning on the spot to the ${c.turn > 0 ? 'right' : 'left'}` : 'standing still');
    if ((c.flags & 2) && !(c.flags & 1)) parts.push(c.nearWolf ? 'biting at a wolf' : 'biting');
    if (c.flags & 16) parts.push(`calling (${(c.pitch ?? 0.5) < 0.4 ? 'deep' : (c.pitch ?? 0.5) > 0.6 ? 'shrill' : 'mid-pitched'}, ${(c.tone ?? 0) < -0.3 ? 'smooth' : (c.tone ?? 0) > 0.3 ? 'harsh' : 'plain'})`);
    if (c.flags & 8) {
      const ready = c.energy >= (meta.repro_energy_fraction ?? 0.5) && c.age >= (meta.maturity_days ?? 0.25);
      parts.push(ready ? 'trying to have a child' : 'wants to breed but is not ready');
    }
    const s = parts.join(', ');
    return s.charAt(0).toUpperCase() + s.slice(1) + '.';
  }

  function inspectorHTML(c, meta, selectedId) {
    if (selectedId == null) return '<div class="inspector-empty">Click a creature on the map, or press <i>Follow best forager</i>.</div>';
    if (!c) return `<div class="inspector-empty">Creature #${selectedId} is not alive right now. It may have died, or not been born yet.</div>`;
    const life = meta.lifespan_days;
    return `
      <div><span class="swatch" style="background:${hsl(c.hue, 50, 50)}"></span><b>Creature #${c.id}</b> · generation ${c.gen}</div>
      <div class="doing">${describe(c, meta)}</div>
      <div class="rows">
        <span>Energy</span><span>${Math.round(c.energy * 100)}%<div class="bar"><div style="width:${Math.min(100, c.energy * 100)}%"></div></div></span>
        <span>Health</span><span>${Math.round((c.health ?? 1) * 100)}%<div class="bar"><div style="width:${Math.min(100, (c.health ?? 1) * 100)}%;background:hsl(5, 65%, 48%)"></div></div></span>
        <span>Age</span><span>${c.age.toFixed(2)} of ${life} days max<div class="bar"><div style="width:${Math.min(100, c.age / life * 100)}%"></div></div></span>
        <span>Pellets eaten</span><span>${c.eaten}</span>
        <span>Children</span><span>${c.children}</span>
        <span>Brain</span><span>${c.links != null ? `${c.links} links, ` : ''}${c.hidden} neurons</span>
        <span>Sight range</span><span>${c.sight != null ? `${c.sight.toFixed(1)} units (eye gene ${c.vision.toFixed(1)})` : `${c.vision.toFixed(1)} units`}</span>
        ${c.fov != null ? `<span>Sight cone</span><span>${Math.round(c.fov * 180 / Math.PI)}° (${c.fov.toFixed(2)} rad, started at 2.40)</span>` : ''}
        ${c.memory != null ? `<span>Neuron memory</span><span>${c.memory < 1 ? `${(c.memory * 1000).toFixed(0)} ms` : `${c.memory.toFixed(1)} s`} average, ${Math.round(c.slow * 100)}% slower than 1 s</span>` : ''}
        <span>Body size</span><span>${(c.r / 0.8).toFixed(2)}× the original${c.parent && c.age < (meta.maturity_days ?? 0.5) ? ' (still growing)' : ''}</span>
        <span>Parents</span><span>${!c.parent ? 'none (started the world)' : c.parent2 ? '#' + c.parent + ' and #' + c.parent2 : '#' + c.parent + ' (bred alone)'}</span>
        <span>Children with a mate</span><span>${c.mates}</span>
        ${c.body ? `
        <span>Water</span><span>${Math.round(c.body.hyd * 100)}%<div class="bar"><div style="width:${c.body.hyd * 100}%;background:hsl(200, 60%, 45%)"></div></div></span>
        <span>Body heat</span><span>${c.body.temp < -0.3 ? 'cold' : c.body.temp > 0.5 ? 'overheating' : 'comfortable'} (${c.body.temp.toFixed(2)})</span>
        <span>Fat store</span><span>${Math.round(c.body.fat * 100)}%<div class="bar"><div style="width:${c.body.fat * 100}%;background:hsl(45, 70%, 50%)"></div></div></span>
        <span>Stamina</span><span>${Math.round(c.body.stamina * 100)}%</span>
        <span>Coat</span><span>${c.body.coat.toFixed(2)} (started at 0.30)</span>
        <span>Diet</span><span>${c.body.diet < 0.35 ? 'plant eater' : c.body.diet > 0.65 ? 'meat eater' : 'eats both'} (${c.body.diet.toFixed(2)})</span>
        <span>Species</span><span>#${c.body.species}</span>` : ''}
        ${c.plasticity != null ? `<span>Learning</span><span>${c.plasticity === 0 ? 'none (pure instinct)' : `gene ${c.plasticity.toFixed(2)} (started at 1.00)`}${meta.learning === false ? ', switched off' : `, learned so far ${(c.learned * 100).toFixed(1)}`}</span>` : ''}
        ${c.family && meta.families && meta.families[c.family - 1] ? `<span>Founding family</span><span><i class="fam-dot" style="background:${FAMILY_COLORS[c.family - 1]}"></i>${esc(meta.families[c.family - 1])}</span>` : ''}
      </div>`;
  }

  function bestForager(fr) { let b = null; for (const c of fr.creatures) if (!b || c.eaten > b.eaten) b = c; return b && b.id; }

  // ---- Skill test ------------------------------------------------------------
  function skillHTML(a, control, when = '') {
    const max = Math.max(a.population.top_quartile, a.random.top_quartile, 1);
    const row = (label, v, color) => `<div class="skill"><span>${label}</span><div class="bar"><div style="width:${v / max * 100}%;background:${color}"></div></div><b>${v.toFixed(1)}</b></div>`;
    const ratio = a.random.mean > 0 ? a.population.mean / a.random.mean : 0;
    return `<div class="explain" style="margin-top:4px">Average pellets eaten in 60 seconds (${a.n} creatures each)${when}:</div>` +
      row(control ? "This world's creatures" : 'Evolved creatures', a.population.mean, css('--accent')) +
      row('Random brains', a.random.mean, css('--muted')) +
      `<div class="explain" style="margin-top:10px">The best quarter: ${a.population.top_quartile.toFixed(1)} vs ${a.random.top_quartile.toFixed(1)} pellets. ` +
      `${Math.round(a.population.share_eating * 100)}% ate something, vs ${Math.round(a.random.share_eating * 100)}% of random brains. ` +
      (control ? '' : ratio >= 1.5 ? `Evolution has made them about ${ratio.toFixed(0)}× better foragers.` : 'Not clearly better than random yet.') + '</div>';
  }

  // ---- Live brain inspector --------------------------------------------------
  function brainHTML(b) {
    if (!b || !b.act || !b.in) return '';
    const v = i => (b.in[i] ?? 0) / 100;
    const act = b.act.map(x => x / 100);
    const dirs = ['far right', 'right', 'ahead', 'left', 'far left'];
    const bestSector = (base, label, color) => {
      let best = 0, idx = -1;
      for (let k = 0; k < 5; k++) { const x = v(base + k); if (x > best) { best = x; idx = k; } }
      return best > 0.05 ? { label: `${label} ${dirs[idx]}`, val: best, color } : null;
    };
    const bilateral = (li, ri, label, color) => {
      const l = v(li), r = v(ri), m = Math.max(l, r);
      if (m <= 0.08) return null;
      const side = Math.abs(l - r) < 0.08 ? 'nearby' : l > r ? 'left' : 'right';
      return { label: `${label} (${side})`, val: m, color };
    };
    const senses = [];
    const push = s => { if (s) senses.push(s); };
    push(bestSector(20, 'Wolf', '#c0492f'));
    push(bestSector(0, 'Food', '#5f8f3a'));
    push(bestSector(5, 'Creature', '#3d6b8f'));
    push(bestSector(34, 'Grazer', '#c9955a'));
    push(bestSector(49, 'Object', '#6b625a'));
    push(bilateral(10, 11, 'Food scent', '#5f8f3a'));
    push(bilateral(47, 48, 'Meat scent', '#8a3a3a'));
    push(bilateral(40, 41, 'Water scent', '#3d6b8f'));
    push(bilateral(27, 28, 'Hearing call', '#8a5fa8'));
    if (Math.abs(v(79)) > 0.1) push({ label: v(79) < 0 ? 'Heard a deep call' : 'Heard a shrill call', val: Math.abs(v(79)), color: v(79) < 0 ? '#c07a3c' : '#8a5fa8' });
    if (Math.abs(v(80)) > 0.1) push({ label: v(80) < 0 ? 'Heard a smooth call' : 'Heard a harsh call', val: Math.abs(v(80)), color: v(80) < 0 ? '#4f9a7d' : '#c0492f' });
    if (v(26) > 0.05) push({ label: 'Pain (bitten)', val: v(26), color: '#c0492f' });
    if (v(39) > 0.25) push({ label: 'Thirst', val: v(39), color: '#3d6b8f' });
    if (1 - v(12) > 0.35) push({ label: 'Hunger', val: 1 - v(12), color: '#c07a3c' });
    if (Math.abs(v(44)) > 0.25) push({ label: v(44) < 0 ? 'Feeling cold' : 'Overheating', val: Math.min(1, Math.abs(v(44))), color: v(44) < 0 ? '#3d6b8f' : '#c0492f' });
    if (v(31) > 0.05) push({ label: 'Mate nearby', val: v(31), color: '#8a5fa8' });
    if (v(30) > 0.08) push({ label: 'Kin call', val: v(30), color: '#4f9a7d' });
    if (v(29) > 0.2) push({ label: 'Kin closeness', val: v(29), color: '#4f9a7d' });
    if (v(42) > 0.5) push({ label: 'In water', val: 1, color: '#3d6b8f' });
    // What the held object feels like (v12: 54 hard, 57 long, 58 edible).
    if (v(54) > 0.05 || v(57) > 0.05 || v(58) > 0.05) {
      const feel = [v(54) > 0.5 && 'hard', v(57) > 0.5 && 'long', v(58) > 0.3 && 'edible'].filter(Boolean);
      push({ label: `Held: ${feel.length ? feel.join(', ') : 'small, soft'}`, val: Math.max(v(54), v(57), v(58)), color: '#6b625a' });
    }
    push(bilateral(59, 60, 'Hard object', '#6b625a'));
    push(bilateral(61, 62, 'Long object', '#7a5a2e'));
    push(bilateral(63, 64, 'Edible object', '#5f8f3a'));
    push(bilateral(65, 66, 'High fruit', '#c0492f'));
    // Shelter (v13): felt temperature here, felt wind here.
    if (v(67) < -0.2) push({ label: 'Cold here', val: Math.min(1, -v(67)), color: '#3d6b8f' });
    if (v(68) > 0.15) push({ label: 'Windy here', val: v(68), color: '#8a8fa8' });
    // The nearest creature in sight (v13).
    if (v(69) > 0.05 || v(70) > 0.05 || v(71) > 0.05) {
      const feel = [v(69) > 0.5 && 'hard', v(70) > 0.5 && 'long', v(71) > 0.3 && 'edible'].filter(Boolean);
      push({ label: `Neighbour holds: ${feel.length ? feel.join(', ') : 'something small'}`, val: Math.max(v(69), v(70), v(71)), color: '#6b625a' });
    }
    if (v(72) > 0.5) push({ label: 'Neighbour eating', val: 0.9, color: '#5f8f3a' });
    if (v(73) > 0.5) push({ label: 'Neighbour resting', val: 0.6, color: '#8a5fa8' });
    // Fire (v14/v22): smoke by side, radiant heat, bilateral glow, held object's heat.
    push(bilateral(74, 75, 'Smoke', '#6b6b6b'));
    if (v(76) > 0.03) push({ label: 'Warmth of a fire', val: Math.min(1, v(76) * 2), color: '#d0603a' });
    push(bilateral(77, 94, 'Fire glow', '#e08a2a'));
    if (v(78) > 0.05) push({ label: v(78) > 0.6 ? 'Holding something burning' : 'Holding something warm', val: v(78), color: '#c0492f' });
    // Wearing (v20) & v22 senses: wind on skin, held softness/sharpness, wetness, torpor.
    push(bilateral(81, 82, 'Soft, warm thing', '#8a5a3c'));
    if (v(83) > 0.05) push({ label: 'Wearing something warm', val: v(83), color: '#8a5a3c' });
    if (v(84) > 0.05) push({ label: 'Neighbour wears something warm', val: v(84), color: '#a07a5a' });
    push(bilateral(95, 96, 'Wind on flank', '#6f8ea8'));
    if (v(97) > 0.1) push({ label: 'Holding something soft', val: v(97), color: '#8a5a3c' });
    if (v(98) > 0.25) push({ label: 'Holding something sharp', val: v(98), color: '#4f7a9a' });
    if (v(99) > 0.15) push({ label: 'Wet / soaked', val: v(99), color: '#2a9bb5' });
    if (v(100) > 0.15) push({ label: 'Deep rest (torpor)', val: v(100), color: '#5b72a8' });
    // Slow intentions (v23 Stage 2): the creature's own slow inner units.
    for (let k = 0; k < 4; k++) if (Math.abs(v(101 + k)) > 0.15) push({ label: `Slow intention ${k + 1} (${['5 s', '12 s', '26 s', '60 s'][k]}) ${v(101 + k) > 0 ? '+' : '−'}`, val: Math.abs(v(101 + k)), color: v(101 + k) > 0 ? '#2f7f9a' : '#8a5fa8' });
    // Remembered places (v21): left/right bearing, then closeness, per slot.
    push(bilateral(85, 86, 'Remembered home', '#4f9a7d'));
    push(bilateral(88, 89, 'Remembered meal spot', '#5f8f3a'));
    push(bilateral(91, 92, 'Remembered danger', '#c0492f'));
    if (v(15) > 0.5) push({ label: 'Bumped', val: 1, color: '#c07a3c' });
    if (v(16) > 0.5) push({ label: 'Just ate', val: 1, color: '#5f8f3a' });
    if (Math.abs(v(56)) > 0.2) push({ label: v(56) > 0 ? 'Uphill ahead' : 'Downhill ahead', val: Math.min(1, Math.abs(v(56))), color: '#6b625a' });
    senses.sort((a, b2) => b2.val - a.val);
    const topSenses = senses.slice(0, 7);

    const biBar = (name, val) => {
      const pct = Math.min(50, Math.abs(val) * 50);
      const left = val >= 0 ? 50 : 50 - pct;
      const col = val >= 0 ? 'var(--accent)' : '#c07a3c';
      return `<div class="act-row ${Math.abs(val) > 0.25 ? 'on' : ''}"><span>${name}</span>` +
        `<div class="act-bar bi"><div class="mid"></div><div class="fill" style="left:${left.toFixed(1)}%;width:${pct.toFixed(1)}%;background:${col}"></div></div>` +
        `<b>${val >= 0 ? '+' : ''}${val.toFixed(2)}</b></div>`;
    };
    const uniBar = (name, val, col = 'var(--accent)') =>
      `<div class="act-row ${val > 0.5 ? 'on' : ''}"><span>${name}</span>` +
      `<div class="act-bar"><div style="width:${Math.max(0, Math.min(100, val * 100)).toFixed(1)}%;background:${val > 0.5 ? col : 'var(--muted)'}"></div></div>` +
      `<b>${Math.round(val * 100)}%</b></div>`;

    const actsHTML =
      biBar('Thrust', act[0]) +
      biBar('Turn', act[1]) +
      uniBar('Bite', act[2], '#5f8f3a') +
      uniBar('Grab', act[3], '#c07a3c') +
      uniBar('Call', act[4], '#8a5fa8') +
      (act.length > 7 ? uniBar('Pitch (shrill)', act[7], '#8a5fa8') : '') +
      (act.length > 8 ? biBar('Tone (harsh)', act[8]) : '') +
      uniBar('Rest', act[5], '#3d6b8f') +
      uniBar('Breed', act[6], '#4f9a7d') +
      (act.length > 9 ? uniBar('Wear', act[9], '#8a5a3c') : '');

    const sensesHTML = topSenses.length
      ? topSenses.map(s => `<div class="sense-row"><span class="sense-label" title="${esc(s.label)}">${esc(s.label)}</span>` +
          `<div class="act-bar"><div style="width:${Math.round(Math.min(1, s.val) * 100)}%;background:${s.color}"></div></div></div>`).join('')
      : '<div class="explain">No strong external senses right now.</div>';

    const hiddenHTML = (b.h || []).map((hv, idx) => {
      const x = hv / 100;
      const a = Math.min(1, Math.abs(x));
      const bg = x >= 0 ? `hsla(28, 72%, 52%, ${(0.12 + 0.85 * a).toFixed(2)})` : `hsla(208, 62%, 52%, ${(0.12 + 0.85 * a).toFixed(2)})`;
      const m = b.mem && b.mem[idx] != null ? b.mem[idx] / 100 : null;
      const tc = m == null ? '' : m < 1 ? `, time constant ${(m * 1000).toFixed(0)} ms` : `, time constant ${m.toFixed(1)} s`;
      const ring = m != null && m > 1 ? ';outline:1px solid rgba(80,60,40,0.55)' : '';
      return `<i class="h-cell" style="background:${bg}${ring}" title="Hidden #${idx + 1}: ${x.toFixed(2)}${tc}"></i>`;
    }).join('');
    const valueHTML = b.value != null
      ? `<div class="explain">Expects ${(b.value / 100).toFixed(2)} ahead · surprise ${(b.delta / 1000) >= 0 ? '+' : ''}${(b.delta / 1000).toFixed(3)} (outlined cells hold memory over 1 s)</div>` : '';

    return `<div class="brain-box"><h3>Live brain${b.links != null ? ` <span class="brain-sub">(${b.links} links)</span>` : ''}</h3>` +
      `<div class="brain-grid"><div><div class="brain-sub">Strongest senses</div>${sensesHTML}</div>` +
      `<div><div class="brain-sub">Actuators</div>${actsHTML}</div></div>` +
      `<div class="hidden-row"><span class="brain-sub" style="margin:0 6px 0 0">Hidden (${b.hidden})</span>${hiddenHTML}</div>${valueHTML}</div>`;
  }

  // ---- Charts ----------------------------------------------------------------
  function lineChart(cv, xs, series, opts = {}) {
    const dpr = window.devicePixelRatio || 1, w = cv.clientWidth, h = cv.clientHeight;
    if (!w || !h) return null;
    cv.width = w * dpr; cv.height = h * dpr;
    const ctx = cv.getContext('2d'); ctx.scale(dpr, dpr);
    const L = 42, R = 10, T = 8, B = 20;
    if (!series.length) {
      ctx.font = '12px -apple-system, sans-serif'; ctx.fillStyle = css('--muted'); ctx.textAlign = 'center';
      ctx.fillText(opts.emptyText || 'All lines hidden. Click a legend pill below to show one.', w / 2, h / 2);
      return null;
    }
    let lo = opts.min ?? Infinity, hi = -Infinity;
    for (const s of series) for (const v of s.values) { if (v == null) continue; if (opts.min === undefined) lo = Math.min(lo, v); hi = Math.max(hi, v); }
    if (!isFinite(lo)) lo = 0; if (!isFinite(hi) || hi <= lo) hi = lo + 1;
    const pad = (hi - lo) * 0.06; hi += pad; if (opts.min === undefined) lo -= pad;
    const x0 = xs[0] ?? 0, x1 = xs[xs.length - 1] ?? 1;
    const X = v => L + (v - x0) / (x1 - x0 || 1) * (w - L - R);
    const Y = v => T + (1 - (v - lo) / (hi - lo)) * (h - T - B);
    ctx.font = '11px -apple-system, sans-serif'; ctx.fillStyle = css('--muted'); ctx.strokeStyle = css('--line'); ctx.lineWidth = 1;
    for (let k = 0; k <= 3; k++) {
      const v = lo + (hi - lo) * k / 3, y = Y(v);
      ctx.beginPath(); ctx.moveTo(L, y); ctx.lineTo(w - R, y); ctx.stroke();
      ctx.textAlign = 'right'; ctx.fillText(Math.abs(hi - lo) < 5 ? v.toFixed(2) : Math.round(v), L - 6, y + 4);
    }
    ctx.textAlign = 'center';
    const first = Math.floor(x0), days = Math.ceil(x1);
    const step = Math.max(1, Math.ceil((days - first) / Math.max(1, Math.floor((w - L - R) / 52))));
    for (let d = first; d <= days; d += step) ctx.fillText(d === first ? `day ${d}` : d, X(d), h - 5);
    if (opts.shadeUntil > x0) { ctx.fillStyle = css('--bg'); ctx.globalAlpha = 0.6; ctx.fillRect(X(x0), T, X(opts.shadeUntil) - X(x0), h - T - B); ctx.globalAlpha = 1; }
    for (const s of series) {
      ctx.beginPath(); ctx.strokeStyle = s.color; ctx.lineWidth = 2;
      let pen = false;
      s.values.forEach((v, i) => { if (v == null) { pen = false; return; } const x = X(xs[i]), y = Y(v); pen ? ctx.lineTo(x, y) : ctx.moveTo(x, y); pen = true; });
      ctx.stroke();
    }
    if (opts.hover != null && xs.length) {
      const i = Math.min(opts.hover, xs.length - 1), x = X(xs[i]);
      ctx.strokeStyle = css('--ink'); ctx.globalAlpha = 0.35; ctx.beginPath(); ctx.moveTo(x, T); ctx.lineTo(x, h - B); ctx.stroke(); ctx.globalAlpha = 1;
      for (const s of series) { if (s.values[i] == null) continue; ctx.beginPath(); ctx.arc(x, Y(s.values[i]), 3.5, 0, Math.PI * 2); ctx.fillStyle = s.color; ctx.fill(); }
      // Stacked multi-line tooltip anchored left or right of cursor, never clipped.
      const header = `Day ${xs[i].toFixed(1)}`;
      const rows = series.map(s => ({ color: s.color, label: s.name, val: s.values[i] == null ? '–' : String(s.fmt ? s.fmt(s.values[i]) : s.values[i]) }));
      ctx.font = '600 11px -apple-system, sans-serif';
      let maxW = ctx.measureText(header).width;
      ctx.font = '11px -apple-system, sans-serif';
      for (const r of rows) maxW = Math.max(maxW, 12 + ctx.measureText(`${r.label}: ${r.val}`).width);
      const padX = 8, padY = 6, rowH = 15;
      const boxW = Math.min(w - L - R - 4, Math.ceil(maxW) + padX * 2);
      const boxH = padY * 2 + 14 + rows.length * rowH;
      const rightSide = x + 10 + boxW <= w - R;
      const bx = rightSide ? x + 10 : Math.max(L + 2, x - 10 - boxW);
      const by = Math.max(T, Math.min(h - B - boxH, T + 2));
      ctx.fillStyle = css('--panel'); ctx.globalAlpha = 0.96;
      ctx.beginPath();
      if (ctx.roundRect) ctx.roundRect(bx, by, boxW, boxH, 6); else ctx.rect(bx, by, boxW, boxH);
      ctx.fill(); ctx.globalAlpha = 1;
      ctx.strokeStyle = css('--line'); ctx.lineWidth = 1; ctx.stroke();
      ctx.fillStyle = css('--ink'); ctx.textAlign = 'left'; ctx.font = '600 11px -apple-system, sans-serif';
      ctx.fillText(header, bx + padX, by + padY + 10);
      ctx.font = '11px -apple-system, sans-serif';
      rows.forEach((r, idx) => {
        const ry = by + padY + 14 + idx * rowH + 11;
        ctx.beginPath(); ctx.arc(bx + padX + 3, ry - 3.5, 3, 0, Math.PI * 2); ctx.fillStyle = r.color; ctx.fill();
        ctx.fillStyle = css('--ink'); ctx.fillText(`${r.label}: ${r.val}`, bx + padX + 11, ry);
      });
    }
    return { X };
  }

  // Moving average. Missing samples (null or negative) are skipped; a
  // window with none left stays missing, which breaks the line there.
  const smooth = (v, k = 6) => v.map((_, i) => {
    let s = 0, n = 0;
    for (let j = Math.max(0, i - k); j <= Math.min(v.length - 1, i + k); j++) { const x = v[j]; if (x == null || x < 0) continue; s += x; n++; }
    return n ? s / n : null;
  });

  // Standard charts with hover read-outs and interactive legend toggles.
  // Click a legend pill to hide/show a line; double-click to solo it.
  //
  // One rule for every chart (Milestone 2.5):
  //  - counts of things alive or standing (creatures, wolves, trees) are drawn
  //    as they are;
  //  - events (kills, births, throws) are drawn as "a day": the total over
  //    the last simulated day;
  //  - shares and averages (%, genes, stores) are smoothed over the same
  //    window, which widens on long runs so a 300-day chart stays readable;
  //  - lines marked `extra` start hidden (their legend pill is greyed out,
  //    one click shows them), so each chart opens with a few main lines;
  //  - lines with no data yet (all empty or zero) are left out, and the
  //    legend names them under "nothing yet".
  // Which lines are shown is remembered per chart in this browser.
  function charts(ids, getStats, opts = {}) {
    const r2 = v => v.toFixed(2);
    const has = (s, ...keys) => keys.every(k => Array.isArray(s[k]) && s[k].length === s.day.length);
    const line = (name, values, color, unit = '', o = {}) =>
      ({ name, values, color, extra: !!o.extra, fmt: o.fmt || (v => `${Math.round(v)}${unit}`) });
    let K = 6, SPD = 12;  // smoothing half-window and samples per day, set per draw
    const avg = (v, scale = 1) => smooth(scale === 1 ? v : v.map(x => x == null ? null : x * scale), K);
    const raw = (v, scale = 1) => scale === 1 ? v : v.map(x => x == null ? null : x * scale);
    const perDay = v => {  // total over the last simulated day (trailing)
      const out = new Array(v.length); let t = 0;
      for (let i = 0; i < v.length; i++) { t += v[i] || 0; if (i >= SPD) t -= v[i - SPD] || 0; out[i] = t; }
      return out;
    };
    const defs = {};
    const def = (id, fn, o = {}) => { if (id) defs[id] = Object.assign(fn, { min: o.min ?? 0 }); };

    // ---- Overview
    def(ids.pop, s => [
      line('creatures', s.population, css('--accent')),
      line('food pellets ÷ 10', raw(s.food, 0.1), css('--food'), '', { fmt: v => `${Math.round(v * 10)} pellets` }),
      ...(has(s, 'food_rate') ? [line('food growing / s', s.food_rate, '#c9a227', '', { fmt: v => `${v.toFixed(1)} / s` })] : []),
    ]);
    def(ids.births, s => [
      line('births a day', perDay(s.births), '#4f9a7d'),
      line('deaths a day', perDay(s.deaths), '#c0492f'),
      ...(has(s, 'reseeds') ? [line('refilled a day', perDay(s.reseeds), '#9aa08f', '', { extra: true })] : []),
    ]);
    def(ids.gen, s => [line('average generation', s.mean_generation, css('--accent'), '', { fmt: v => v.toFixed(1) })]);
    def(ids.forage, s => [line('pellets a minute', avg(s.food_per_min), css('--accent'), '', { fmt: v => v.toFixed(1) })]);

    // ---- Survival
    def(ids.wolves, s => has(s, 'wolves') ? [
      line('wolves alive', s.wolves, '#6b625a'),
      line('creatures caught a day', perDay(s.wolf_kills), '#c0492f'),
      line('wolves killed a day', perDay(s.wolves_killed), css('--accent')),
      ...(has(s, 'grazers') ? [
        line('grazers alive', s.grazers, '#c9955a'),
        line('grazers caught by wolves a day', perDay(s.grazers_caught), '#8a5a3c', '', { extra: true }),
        line('grazers hunted by creatures a day', perDay(s.grazers_hunted), '#4f9a7d', '', { extra: true }),
      ] : []),
      ...(has(s, 'wolf_reseeds') ? [
        line('wolves arriving from the edge a day', perDay(s.wolf_reseeds), '#9a8a7a', '', { extra: true }),
        line('wolf belly fullness %', s.wolf_stomach.map(v => v * 100), '#a8475f', '%', { extra: true }),
        line('wolves near their den %', s.wolves_near_home, '#5f7fa8', '%', { extra: true }),
      ] : []),
    ] : []);
    def(ids.deaths, s => {
      if (!has(s, 'deaths', 'wolf_kills')) return [];
      const causes = [['wolves', s.wolf_kills, '#6b625a'], ['cold', s.cold_deaths, '#3d6b8f'],
                      ['thirst', s.thirst_deaths, '#2a9bb5'], ['fire', s.burn_deaths, '#e0702a']].filter(c => c[1]);
      const other = s.deaths.map((d, i) => Math.max(0, d - causes.reduce((t, c) => t + (c[1][i] || 0), 0)));
      return [...causes.map(([n, v, c]) => line(n, perDay(v), c, ' a day')),
              line('hunger, age or wounds', perDay(other), '#c9a227', ' a day')];
    });
    def(ids.shelter, s => has(s, 'shelter') ? [
      line('shelter of cold creatures', avg(s.shelter), '#2f6b2f', '%'),
      line('shelter at random spots', avg(s.shelter_baseline), '#9aa08f', '%'),
      line('feeling cold', avg(s.cold_creatures.map((c, i) => s.population[i] ? 100 * c / s.population[i] : null)), '#8a8fa8', '%'),
      ...(has(s, 'alcove_share') ? [line('in rock alcoves', avg(s.alcove_share), '#6b625a', '%', { extra: true })] : []),
      ...(has(s, 'torpor') ? [line('in deep rest (torpor)', avg(s.torpor), '#5b72a8', '%', { extra: true })] : []),
      ...(has(s, 'wetness') ? [line('wetness', avg(s.wetness), '#2a9bb5', '%', { extra: true })] : []),
      line('felt temperature ×100', raw(s.felt_temp, 100), '#3d6b8f', '', { extra: true }),
    ] : []);
    def(ids.young, s => has(s, 'juveniles') ? [
      line('growing young', s.juveniles, '#c9a227'),
      line('young died a day', perDay(s.juvenile_deaths), '#8a3a3a'),
      line('young touching kin', avg(s.juvenile_huddle), '#4f9a7d', '%'),
      line('energy nursed a day', perDay(s.nursed), '#d0603a', '', { extra: true }),
    ] : []);

    // ---- Social
    def(ids.calls, s => has(s, 'calling') ? [
      line('calling', avg(s.calling), '#8a5fa8', '%'),
      line('calling when near a wolf', avg(s.calling_near_wolf), '#c0492f', '%'),
      ...(has(s, 'wolves_hearing') ? [line('wolves hearing a call', avg(s.wolves_hearing), '#6b625a', '%', { extra: true })] : []),
      ...(has(s, 'muffled_sheltered') ? [line('sheltered calls muffled', avg(s.muffled_sheltered), '#2a9bb5', '%', { extra: true })] : []),
    ] : []);
    def(ids.sounds, s => has(s, 'call_pitch') ? [
      line('pitch (0 deep, 100 shrill)', avg(s.call_pitch), '#c07a3c'),
      line('pitch near wolves', avg(s.call_pitch_near_wolf), '#8a3a3a'),
      ...(has(s, 'call_tone') ? [
        line('tone (0 smooth, 100 harsh)', avg(s.call_tone), '#c9a227'),
        line('tone near wolves', avg(s.call_tone_near_wolf), '#7a5a2e'),
      ] : []),
    ] : []);
    def(ids.kin, s => has(s, 'neighbor_kinship') ? [
      line('nearest neighbour is family', avg(s.neighbor_kinship, 100), '#4f9a7d', '%'),
      ...(has(s, 'two_parent') ? [line('births with two parents', avg(s.two_parent), '#3d6b8f', '%')] : []),
      ...(has(s, 'species') ? [line('species', s.species, '#8a5fa8')] : []),
      ...(has(s, 'young_species') ? [line('young species (protected)', s.young_species, '#9ac46a', '', { extra: true })] : []),
      ...(has(s, 'creature_fights') ? [line('non-kin fights a day', perDay(s.creature_fights), '#c0492f', '', { extra: true })] : []),
      ...(has(s, 'creature_kills') ? [line('non-kin kills a day', perDay(s.creature_kills), '#8a2a2a', '', { extra: true })] : []),
    ] : []);

    // ---- Bodies
    def(ids.genes, s => [...(has(s, 'mean_links') ? [['brain links', s.mean_links, '#c07a3c']] : [['brain size', s.mean_hidden, '#c07a3c']]),
                         ['body size', s.mean_size, '#3d6b8f'],
                         ['leg speed', s.mean_speed, '#8a5fa8'], ['sight range', s.mean_vision, '#4f9a7d'],
                         ...(has(s, 'mean_fov') ? [['sight cone', s.mean_fov, '#2f7f9a', true], ['neuron memory', s.mean_memory_s, '#a8475f', true]] : [])]
                         // Relative to the first sample that has a value (v16 genes are 0 in older samples).
                         .map(([n, v, c, extra]) => { const b = v.find(x => x > 0) || 1; return line(n, avg(v.map(x => x > 0 ? x / b : null)), c, '', { fmt: r2, extra }); }),
        { min: null });
    def(ids.body, s => has(s, 'hydration') ? [
      line('water', avg(s.hydration, 100), '#3d6b8f', '%'),
      line('fat store', avg(s.fat, 100), '#c9a227', '%'),
      line('coat gene ×100', avg(s.coat, 100), '#8a5fa8'),
      line('meat in diet gene ×100', avg(s.diet, 100), '#c0492f'),
    ] : []);
    def(ids.learning, s => has(s, 'plasticity') ? [
      line('learning gene ×100', avg(s.plasticity, 100), '#4f9a7d'),
      line('learned so far ×10', avg(s.learned, 10), '#6b625a'),
      ...(has(s, 'slow_neurons') ? [line('slow (memory) neurons', avg(s.slow_neurons), '#a8475f', '%', { extra: true })] : []),
      ...(has(s, 'mean_intent') ? [line('slow intentions, strength', avg(s.mean_intent), '#2f7f9a', '%', { extra: true }),
                                   line('moments relived a day', avg(s.replays_per_day), '#8a5fa8', '', { extra: true }),
                                   line('curiosity reward ×1000', avg(s.curiosity), '#c9a227', '', { extra: true })] : []),
    ] : []);

    // ---- Tools & land
    def(ids.wearing, s => has(s, 'wearing') ? [
      line('wearing something in winter', avg(s.wearing_cold), '#3d6b8f', '%'),
      line('wearing something in summer', avg(s.wearing_warm), '#d0603a', '%'),
      line('pelts about', s.pelts, '#8a5a3c', '', { extra: true }),
      line('fibre tufts about', s.fibers, '#c9b46a', '', { extra: true }),
      line('loose branches', s.branches, '#6b4a2a', '', { extra: true }),
      line('stones in piles', s.stones_in_piles, '#8a8fa8', '', { extra: true }),
      line('pelts from kills a day', perDay(s.pelts_dropped), '#c0492f', '', { extra: true }),
      line('coat warmth genes give', s.coat_band, '#8a5fa8', '%', { extra: true }),
    ] : []);
    def(ids.places, s => has(s, 'home_known') ? [
      line('remember a home', avg(s.home_known), '#4f9a7d', '%'),
      line('near their home now', avg(s.near_home), '#3d6b8f', '%'),
      line('remember where they got hurt', avg(s.danger_known), '#c0492f', '%', { extra: true }),
      line('places remembered (of 3)', avg(s.places_known), '#6b625a', '', { extra: true, fmt: v => v.toFixed(2) }),
      line('seconds of watching kin, per day of life', avg(s.imitation), '#8a5fa8', '', { extra: true }),
      line('age at death (days)', avg(s.lifespan), '#8a8fa8', '', { extra: true }),
    ] : []);
    def(ids.objects, s => has(s, 'holding') ? [
      line('carrying something', s.holding, '#6b625a'),
      line('throws a day', perDay(s.throws), '#c07a3c'),
      ...(has(s, 'nuts_cracked') ? [
        line('nuts cracked with a tool a day', perDay(s.nuts_cracked), '#7a5a2e'),
        line('fruit knocked down a day', perDay(s.fruit_knocked), '#d0603a'),
        line('nuts hit by a throw a day', perDay(s.nuts_smashed), '#b08a50', '', { extra: true }),
      ] : []),
      line('thrown hits a day', perDay(s.stone_hits), '#c0492f', '', { extra: true }),
      ...(has(s, 'drops') ? [line('set down a day', perDay(s.drops), '#8a8fa8', '', { extra: true })] : []),
      ...(has(s, 'knaps') ? [line('tools sharpened a day', perDay(s.knaps), '#4f7a9a', '', { extra: true })] : []),
      ...(has(s, 'butchered') ? [line('meat butchered a day', perDay(s.butchered), '#a83a3a', '', { extra: true })] : []),
      ...(has(s, 'tubers_dug') ? [line('tubers dug a day', perDay(s.tubers_dug), '#8a6a3a', '', { extra: true })] : []),
      ...(has(s, 'cured_food') ? [line('cured food stored', s.cured_food, '#c9a227', '', { extra: true })] : []),
      line('meat eaten a day', perDay(s.meat_eaten), '#8a3a3a', '', { extra: true }),
      // Old replays drew species here; live and new pages show it with family.
      ...(!ids.kin && has(s, 'species') ? [line('species', s.species, '#4f9a7d')] : []),
    ] : []);
    def(ids.land, s => has(s, 'moisture') ? [
      line('soil moisture', avg(s.moisture, 100), '#3d6b8f', '%'),
      line('soil fertility', avg(s.fertility, 100), '#4f9a7d', '%'),
      line('trees', s.trees, '#2f6b2f'),
      line('trees sprouted a day', perDay(s.sprouted), '#9ac46a', '', { extra: true }),
      ...(has(s, 'trees_died') ? [line('trees died a day', perDay(s.trees_died), '#8a5a3a', '', { extra: true })] : []),
      line('wind', avg(s.wind, 100), '#8a8fa8', '%', { extra: true }),
      ...(has(s, 'rain') ? [line('rain intensity', avg(s.rain), '#2a9bb5', '%', { extra: true })] : []),
      ...(has(s, 'trampling') ? [line('worn trails', avg(s.trampling), '#b08a50', '%', { extra: true })] : []),
    ] : []);

    // ---- Fire & plants
    def(ids.fire, s => has(s, 'burning_cells') ? [
      line('ground burning ÷ 10', raw(s.burning_cells, 0.1), '#e08a2a', '', { fmt: v => `${Math.round(v * 10)} cells` }),
      line('ground fuel', avg(s.fuel, 100), '#9ac46a', '%'),
      line('fires lit by lightning a day', perDay(s.lightning_fires), '#8a8fa8'),
      line('fires lit by a spark a day', perDay(s.spark_fires), '#c0492f'),
    ] : []);
    def(ids.fireuse, s => has(s, 'sparks') ? [
      line('sparks struck a day', perDay(s.sparks), '#c9a227'),
      line('cooked meals a day', perDay(s.cooked_eaten), '#b0702a'),
      line('cold ones by a fire', avg(s.near_fire_cold), '#3d6b8f', '%'),
      line('carrying fire', s.torches, '#d0603a'),
      line('nuts roasted open a day', perDay(s.nuts_roasted), '#7a5a2e', '', { extra: true }),
    ] : []);
    def(ids.seeds, s => has(s, 'fruit_trees') ? [
      line('fruit trees', s.fruit_trees, '#c0492f'),
      line('fruit calories', avg(s.fruit_calories), '#d0603a'),
      line('grown from carried seeds a day', perDay(s.seeds_carried), '#9ac46a'),
      line('nut shell hardness ×100', avg(s.nut_hardness, 100), '#7a5a2e'),
      line('tree hardiness ×100', avg(s.tree_hardiness, 100), '#4f9a7d', '', { extra: true }),
      line('all trees', s.trees, '#2f6b2f', '', { extra: true }),
    ] : []);
    def(ids.families, s => (opts.families || []).map((name, k) => s['family' + (k + 1)] ?
      line(name, s['family' + (k + 1)], FAMILY_COLORS[k]) : null).filter(Boolean));

    // Shown / hidden lines, by name, remembered per chart: true = hidden.
    const store = (() => { try { return window.localStorage; } catch (e) { return null; } })();
    const choice = {};
    const choices = id => {
      if (!choice[id]) { try { choice[id] = JSON.parse(store && store.getItem('veldt.lines.' + id)) || {}; } catch (e) { choice[id] = {}; } }
      return choice[id];
    };
    const remember = id => { try { store && store.setItem('veldt.lines.' + id, JSON.stringify(choice[id])); } catch (e) { /* private mode */ } };
    const isHidden = (id, x) => { const c = choices(id); return x.name in c ? c[x.name] : x.extra; };
    const empty = x => !x.values.some(v => v != null && v !== 0);
    const hover = {}, legKey = {};

    const syncLegend = (id, all, waiting) => {
      const cv = document.getElementById(id);
      const leg = cv && cv.parentElement ? cv.parentElement.querySelector('.legend') : null;
      if (!leg) return;
      const sig = all.map(x => `${x.name}:${x.color}:${isHidden(id, x) ? 0 : 1}`).join('|') + '#' + waiting.join('|');
      if (legKey[id] === sig) return;
      legKey[id] = sig;
      const changed = all.some(x => x.name in choices(id) && choices(id)[x.name] !== x.extra);
      leg.innerHTML = (all.length > 1 ? all.map((x, idx) =>
        `<button type="button" class="leg-item ${isHidden(id, x) ? 'off' : ''}" data-idx="${idx}" aria-pressed="${!isHidden(id, x)}" title="Click to show or hide · double-click to show only this line">` +
        `<i style="background:${x.color}"></i>${esc(x.name)}</button>`).join('') : '') +
        (changed && all.length > 1 ? `<button type="button" class="leg-reset" data-reset="1" title="Back to this chart's main lines">Reset</button>` : '') +
        (waiting.length ? `<span class="leg-waiting" title="These lines appear once there is something to count">Nothing yet: ${waiting.map(esc).join(', ')}</span>` : '');
      const c = choices(id);
      for (const btn of leg.querySelectorAll('.leg-item')) {
        const x = all[+btn.dataset.idx];
        btn.onclick = () => { c[x.name] = !isHidden(id, x); remember(id); one(id); };
        btn.ondblclick = e => {
          e.preventDefault();
          const soloed = all.every(y => (y === x) !== isHidden(id, y));
          for (const y of all) { if (soloed) delete c[y.name]; else c[y.name] = y !== x; }
          remember(id); one(id);
        };
      }
      const rst = leg.querySelector('.leg-reset');
      if (rst) rst.onclick = () => { for (const y of all) delete c[y.name]; remember(id); one(id); };
    };

    const one = id => {
      const cv = document.getElementById(id);
      const s = getStats(); if (!cv || !s || !s.day.length) return;
      if (cv.offsetParent === null) return;  // on a hidden tab: drawn when shown
      K = Math.max(6, Math.round(s.day.length / 240));
      SPD = s.day.length > 1 && s.day[1] > s.day[0] ? Math.max(1, Math.round(1 / (s.day[1] - s.day[0]))) : 12;
      const every = defs[id](s);
      const all = every.filter(x => !empty(x));
      const waiting = every.filter(empty).map(x => x.name);
      syncLegend(id, all, waiting);
      const vis = all.filter(x => !isHidden(id, x));
      const r = lineChart(cv, s.day, vis, { min: defs[id].min ?? undefined, hover: hover[id], shadeUntil: opts.shadeUntil,
        emptyText: all.length ? null : 'Nothing to show yet: these lines appear once it happens in the world.' });
      defs[id]._X = r ? r.X : null;
    };
    for (const id of Object.keys(defs)) {
      const cv = document.getElementById(id);
      if (!cv) continue;
      cv.addEventListener('mousemove', e => {
        const s = getStats(), X = defs[id]._X; if (!s || !X) return;
        const x = e.clientX - cv.getBoundingClientRect().left;
        // Days are sorted: binary search for the nearest sample.
        let a = 0, b = s.day.length - 1;
        while (b - a > 1) { const m = (a + b) >> 1; if (X(s.day[m]) < x) a = m; else b = m; }
        const best = Math.abs(X(s.day[a]) - x) <= Math.abs(X(s.day[b]) - x) ? a : b;
        if (hover[id] === best) return;
        hover[id] = best; one(id);
      });
      cv.addEventListener('mouseleave', () => { hover[id] = null; one(id); });
    }
    return { draw: () => Object.keys(defs).filter(id => document.getElementById(id)).forEach(one) };
  }

  const FAMILY_COLORS = ['#c0492f', '#3d6b8f', '#c9a227', '#4f9a7d'];
  const esc = v => String(v).replace(/[&<>"']/g, ch => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[ch]);

  // ---- Map key ---------------------------------------------------------------
  function drawKey() {
    const k = (id, fn) => { const cv = document.getElementById(id); if (!cv) return; const ctx = cv.getContext('2d'); ctx.clearRect(0, 0, 52, 52); ctx.fillStyle = css('--ground'); ctx.fillRect(0, 0, 52, 52); fn(ctx); };
    k('k-creature', c => drawBody(c, 22, 26, 0, 12, 150, { energy: 0.8 }));
    k('k-bite', c => drawBody(c, 22, 26, 0, 12, 30, { energy: 0.8, biting: true, ate: true }));
    k('k-rest', c => drawBody(c, 22, 26, 0, 12, 210, { energy: 0.8, resting: true }));
    k('k-food', c => { c.fillStyle = css('--food'); for (const [x, y] of [[14, 18], [30, 14], [24, 32], [38, 36]]) { c.beginPath(); c.arc(x, y, 3.5, 0, Math.PI * 2); c.fill(); } });
    k('k-patch', c => { c.beginPath(); c.arc(26, 26, 22, 0, Math.PI * 2); c.fillStyle = css('--patch'); c.globalAlpha = 0.7; c.fill(); c.globalAlpha = 1; });
    k('k-grazer', c => drawGrazer(c, 26, 26, 0, 8));
    k('k-wolf', c => drawWolf(c, 28, 26, 0, 9, { health: 1 }));
    k('k-call', c => { drawBody(c, 26, 26, 0, 8, 200, { energy: 0.8 }); for (const [r, hue, lw, dash] of [[12, 270, 1, 0], [22, 28, 2.2, 5]]) { c.beginPath(); c.arc(26, 26, r, 0, Math.PI * 2); c.setLineDash(dash ? [dash, dash * 0.7] : []); c.strokeStyle = `hsla(${hue}, 72%, 48%, 0.7)`; c.lineWidth = lw; c.stroke(); c.setLineDash([]); } });
    k('k-hurt', c => { drawBody(c, 22, 30, 0, 11, 150, { energy: 0.8 }); c.fillStyle = 'hsla(5, 70%, 45%, 0.35)'; c.fillRect(11, 8, 22, 4); c.fillStyle = 'hsl(5, 75%, 48%)'; c.fillRect(11, 8, 11, 4); });
    k('k-hill', c => { for (const [r, a] of [[22, 0.12], [15, 0.2], [8, 0.3]]) { c.beginPath(); c.arc(26, 26, r, 0, Math.PI * 2); c.fillStyle = `rgba(255,255,245,${a})`; c.fill(); c.strokeStyle = 'rgba(255,255,245,0.35)'; c.lineWidth = 1; c.stroke(); } });
    k('k-pond', c => { c.beginPath(); c.arc(26, 26, 20, 0, Math.PI * 2); c.fillStyle = 'hsl(200, 50%, 40%)'; c.fill(); });
    k('k-objects', c => { drawObject(c, 14, 16, 0, 5); drawObject(c, 30, 34, 1, 5, 0.4); drawObject(c, 40, 14, 2, 5); drawObject(c, 14, 38, 3, 5); drawObject(c, 43, 42, 4, 4); drawObject(c, 26, 11, 5, 4); });
    k('k-soil', c => { c.fillStyle = 'rgba(70,150,70,0.35)'; c.fillRect(0, 0, 26, 52); c.fillStyle = 'rgba(170,135,70,0.35)'; c.fillRect(26, 0, 26, 52); });
    k('k-trees', c => { drawTree(c, 17, 18, 13, 0, 4, 5); drawTree(c, 36, 36, 12, 1, 0, 5); });
    k('k-meat', c => { c.fillStyle = 'hsl(355, 60%, 42%)'; for (const [x, y] of [[16, 20], [28, 16], [24, 32], [36, 30]]) { c.beginPath(); c.arc(x, y, 3.5, 0, Math.PI * 2); c.fill(); } });
    k('k-night', c => { drawBody(c, 26, 26, 0, 10, 150, { energy: 0.8 }); c.fillStyle = 'rgba(12, 18, 48, 0.45)'; c.fillRect(0, 0, 52, 52); });
    k('k-fire', c => { c.fillStyle = 'rgba(58,52,46,0.55)'; c.fillRect(0, 26, 52, 26); drawFire(c, { n: 2, flame: '9000', trees: [], hot: [{ x: 38, y: 40, heat: 1, burning: 1 }] }, v => v, v => v, 1, 26); });
    k('k-cooked', c => { for (const [x, y] of [[16, 20], [28, 16], [24, 32], [36, 30]]) { c.beginPath(); c.arc(x, y, 3.5, 0, Math.PI * 2); c.fillStyle = 'hsl(32, 70%, 45%)'; c.fill(); c.lineWidth = 1; c.strokeStyle = 'hsl(25, 60%, 20%)'; c.stroke(); } });
    k('k-cone', c => { c.beginPath(); c.moveTo(8, 26); c.arc(8, 26, 40, -0.6, 0.6); c.closePath(); c.fillStyle = hsl(150, 60, 55, 0.25); c.fill(); c.strokeStyle = hsl(150, 60, 40, 0.6); c.lineWidth = 1.5; c.stroke(); });
  }

  // "Summer, year 41 (drought)" from a frame's season.
  function seasonName(s) {
    if (!s) return '–';
    const names = ['Spring', 'Summer', 'Autumn', 'Winter'];
    const n = names[Math.floor(((s.phase + 0.125) % 1) * 4)];
    const ev = s.event === 1 ? ' · drought year' : s.event === 2 ? ' · hard winter year' : '';
    return `${n}, year ${s.year + 1}${ev}`;
  }
  function timeOfDay(light) { return light == null ? '' : light < 0.15 ? 'night' : light < 0.5 ? 'dusk or dawn' : 'day'; }

  return { FAMILY_COLORS, esc, css, hsl, decode, blend, seasonName, timeOfDay, drawObject, drawBody, drawWolf, drawGrazer, drawWorld, pick, describe, inspectorHTML, brainHTML, bestForager, skillHTML, lineChart, charts, drawKey };
})();
