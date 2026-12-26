(() => {
  const state = {
    themes: [],
    activeTheme: "default",
    currentTheme: "default",
    tab: "menus",
    snapGrid: true,
    showOutlines: true,
    screens: [],
    allWidgets: {},
    selectedScreenIdx: 0,
    menuOverrides: {}, // widgetName -> override dict
    bitmapOverrides: [], // [{bitmap, frame, png}]
    bitmaps: [], // [{name, category, frames}]
    mapPlaceholders: [],
    selectedBitmapName: null,
    backdropCategory: "all",
    backdropFilter: "",
    selectedWidget: null,
    hudData: { elements: [], textures: [] },
    selectedHudId: null,
    overlayData: { elements: [] },
    selectedOverlayId: null,
    forgeData: { areas: [] },
    selectedForgeId: null,
    manifest: {},
    fontsData: { fonts: [], available_ttf: [] },
    assetsData: { theme_pngs: [], stock_pngs: [] },
    mapCards: [],
    uiMaps: [],
    hasBackup: false,
    selectedMapId: "a10",
    mapCategory: "all",
    mapFilter: "",
    guideMarkdown: "",
    menuFilter: "",
    drag: null,
  };

  function escHtml(s) {
    return String(s || "").replace(/[&<>"]/g, (ch) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", "\"": "&quot;" }[ch]));
  }

  const $ = (id) => document.getElementById(id);

  function setStatus(msg) {
    $("statusBanner").textContent = msg;
  }

  async function api(url, opts = {}) {
    const res = await fetch(url, {
      headers: { "Content-Type": "application/json" },
      ...opts,
    });
    const data = await res.json();
    if (!res.ok) throw new Error(data.error || `HTTP ${res.status}`);
    return data;
  }

  function snap(v) {
    return state.snapGrid ? Math.round(v / 8) * 8 : Math.round(v);
  }

  function ensureEditableThemeNotice() {
    if (state.currentTheme.toLowerCase() === "default") {
      setStatus("Viewing built-in DEFAULT (read-only). Click '+ New' or 'Clone' to edit!");
      return false;
    }
    return true;
  }

  async function loadThemes(selectId) {
    const data = await api("/api/themes");
    state.themes = data.themes || [];
    state.activeTheme = data.active || "default";
    if (selectId) state.currentTheme = selectId;
    else if (!state.themes.find((t) => t.id === state.currentTheme)) {
      state.currentTheme = state.activeTheme || "default";
    }
    const sel = $("themeSelect");
    sel.innerHTML = "";
    for (const t of state.themes) {
      const opt = document.createElement("option");
      opt.value = t.id;
      opt.textContent = `${t.name} (${t.id})${t.id === state.activeTheme ? " [ACTIVE]" : ""}`;
      if (t.id === state.currentTheme) opt.selected = true;
      sel.appendChild(opt);
    }
    await loadCurrentThemeData();
  }

  async function loadCurrentThemeData() {
    const tid = encodeURIComponent(state.currentTheme);
    setStatus(`Loading ${state.currentTheme}...`);
    const [manifest, menus, hud, overlays, forge, fonts, assets, mapCardsResp, uiMapsResp, guideResp] = await Promise.all([
      api(`/api/theme/${tid}/manifest`),
      api(`/api/theme/${tid}/menus`),
      api(`/api/theme/${tid}/hud`),
      api(`/api/theme/${tid}/overlays`),
      api(`/api/theme/${tid}/forge`),
      api(`/api/theme/${tid}/fonts`),
      api(`/api/theme/${tid}/assets`),
      api(`/api/theme/${tid}/map-cards`),
      api(`/api/ui-maps?theme=${tid}`),
      api(`/api/theme/${tid}/guide`),
    ]);
    state.manifest = manifest;
    state.uiMaps = uiMapsResp.maps || [];
    state.screens = menus.screens || [];
    state.allWidgets = menus.all_widgets || {};
    state.menuOverrides = {};
    for (const ov of menus.overrides || []) {
      if (ov.widget) state.menuOverrides[ov.widget] = ov;
    }
    state.bitmapOverrides = menus.bitmap_overrides || [];
    state.bitmaps = menus.bitmaps || [];
    state.mapPlaceholders = menus.map_placeholders || [];
    if (!state.selectedBitmapName) state.selectedBitmapName = "__map_placeholders__";
    state.hudData = hud;
    state.overlayData = overlays;
    state.forgeData = forge;
    state.fontsData = fonts;
    state.assetsData = assets;
    state.mapCards = mapCardsResp.cards || [];
    state.hasBackup = !!mapCardsResp.has_backup;
    state.guideMarkdown = guideResp.markdown || "";
    if (!state.mapCards.find((c) => c.map_id === state.selectedMapId) && state.mapCards.length) {
      state.selectedMapId = state.mapCards[0].map_id;
    }
    const restoreBtn = $("btnRestoreBackup");
    if (restoreBtn) restoreBtn.disabled = !state.hasBackup;
    state.selectedWidget = null;
    if (state.selectedScreenIdx >= state.screens.length) state.selectedScreenIdx = 0;
    if (!state.selectedHudId && state.hudData.elements.length) state.selectedHudId = state.hudData.elements[0].id;
    if (!state.selectedOverlayId && state.overlayData.elements.length) state.selectedOverlayId = state.overlayData.elements[0].id;
    if (!state.selectedForgeId && state.forgeData.areas.length) state.forgeData.areas[0].id && (state.selectedForgeId = state.forgeData.areas[0].id);
    setStatus(`Loaded theme: ${state.currentTheme}`);
    renderAll();
  }

  function renderAll() {
    renderSidebar();
    renderCanvas();
    renderInspector();
  }

  function renderSidebar() {
    const list = $("sidebarList");
    list.innerHTML = "";
    if (state.tab === "menus") {
      const search = document.createElement("input");
      search.className = "search-box";
      search.placeholder = "Filter screens (server, lobby, pause...)";
      search.value = state.menuFilter;
      search.oninput = (e) => {
        state.menuFilter = e.target.value;
        renderSidebar();
      };
      list.appendChild(search);
      const q = state.menuFilter.trim().toLowerCase();
      for (const sc_row of state.screens.map((sc, idx) => ({ sc, idx }))) {
        const { sc, idx } = sc_row;
        if (q && !sc.screen.toLowerCase().includes(q) && !sc.file.toLowerCase().includes(q)) continue;
        const item = document.createElement("div");
        item.className = "list-item" + (idx === state.selectedScreenIdx ? " active" : "");
        item.textContent = sc.file.replace(/^ce\//, "").replace(/\.xml$/, "");
        item.onclick = () => {
          state.selectedScreenIdx = idx;
          state.selectedWidget = null;
          renderAll();
        };
        list.appendChild(item);
      }
    } else if (state.tab === "maps") {
      const pills = document.createElement("div");
      pills.className = "filter-pills";
      [["all", "All"], ["campaign", "Campaign"], ["multiplayer", "MP"], ["custom", "Custom"]].forEach(([cat, lbl]) => {
        const b = document.createElement("button");
        b.className = "pill-btn" + (state.mapCategory === cat ? " active" : "");
        b.textContent = lbl;
        b.onclick = () => { state.mapCategory = cat; renderSidebar(); };
        pills.appendChild(b);
      });
      list.appendChild(pills);
      const search = document.createElement("input");
      search.className = "search-box";
      search.placeholder = "Filter maps by name or ID...";
      search.value = state.mapFilter;
      search.oninput = () => { state.mapFilter = search.value; renderSidebar(); };
      list.appendChild(search);
      const q = state.mapFilter.trim().toLowerCase();
      for (const c of state.mapCards) {
        if (state.mapCategory !== "all" && c.category !== state.mapCategory) continue;
        const disp = c.name || c.default_name;
        if (q && !c.map_id.toLowerCase().includes(q) && !disp.toLowerCase().includes(q)) continue;
        const row = document.createElement("div");
        row.className = "list-item" + (c.map_id === state.selectedMapId ? " active" : "");
        row.textContent = `${disp} [${c.map_id}]${c.customized ? " *" : ""}`;
        row.onclick = () => { state.selectedMapId = c.map_id; renderAll(); };
        list.appendChild(row);
      }
    } else if (state.tab === "backdrops") {
      const pills = document.createElement("div");
      pills.className = "filter-pills";
      [["all", "All"], ["backdrop", "Backdrops"], ["placeholder", "Placeholders"], ["button", "Buttons"], ["header", "Headers"]].forEach(([cat, lbl]) => {
        const b = document.createElement("button");
        b.className = "pill-btn" + (state.backdropCategory === cat ? " active" : "");
        b.textContent = lbl;
        b.onclick = () => { state.backdropCategory = cat; renderSidebar(); };
        pills.appendChild(b);
      });
      list.appendChild(pills);

      const search = document.createElement("input");
      search.className = "search-box";
      search.placeholder = "Filter bitmaps (gradient, list_field, alert...)";
      search.value = state.backdropFilter;
      search.oninput = (e) => { state.backdropFilter = e.target.value; renderSidebar(); };
      list.appendChild(search);

      const mpItem = document.createElement("div");
      mpItem.className = "list-item" + (state.selectedBitmapName === "__map_placeholders__" ? " active" : "");
      mpItem.textContent = "★ Unknown / Custom Map Placeholders";
      mpItem.onclick = () => { state.selectedBitmapName = "__map_placeholders__"; renderAll(); };
      list.appendChild(mpItem);

      const q = state.backdropFilter.trim().toLowerCase();
      for (const bm of state.bitmaps) {
        if (state.backdropCategory !== "all" && bm.category !== state.backdropCategory) continue;
        if (q && !bm.name.toLowerCase().includes(q)) continue;
        const ovCount = state.bitmapOverrides.filter((o) => o.bitmap === bm.name).length;
        const item = document.createElement("div");
        item.className = "list-item" + (state.selectedBitmapName === bm.name ? " active" : "");
        item.innerHTML = `${bm.name} <span class="anchor-tag">${bm.frames.length}f${ovCount ? " *" : ""}</span>`;
        item.onclick = () => { state.selectedBitmapName = bm.name; renderAll(); };
        list.appendChild(item);
      }
    } else if (state.tab === "hud") {
      for (const el of state.hudData.elements) {
        const item = document.createElement("div");
        item.className = "list-item" + (el.id === state.selectedHudId ? " active" : "");
        item.innerHTML = `${el.id} <span class="anchor-tag">${el.anchor || "default"}</span>`;
        item.onclick = () => {
          state.selectedHudId = el.id;
          renderAll();
        };
        list.appendChild(item);
      }
    } else if (state.tab === "overlays") {
      for (const el of state.overlayData.elements) {
        const item = document.createElement("div");
        item.className = "list-item" + (el.id === state.selectedOverlayId ? " active" : "");
        item.textContent = el.id;
        item.onclick = () => {
          state.selectedOverlayId = el.id;
          renderAll();
        };
        list.appendChild(item);
      }
    } else if (state.tab === "forge") {
      for (const a of state.forgeData.areas) {
        const item = document.createElement("div");
        item.className = "list-item" + (a.id === state.selectedForgeId ? " active" : "");
        item.textContent = a.id;
        item.onclick = () => {
          state.selectedForgeId = a.id;
          renderAll();
        };
        list.appendChild(item);
      }
    } else if (state.tab === "colors") {
      const p = document.createElement("div");
      p.className = "muted";
      p.textContent = "Edit theme.toml palette slots, metadata, and TrueType font mappings in the Inspector.";
      list.appendChild(p);
    } else if (state.tab === "assets") {
      const title = document.createElement("div");
      title.className = "muted";
      title.textContent = `Theme PNGs (${state.assetsData.theme_pngs.length}) / Stock PNGs (${state.assetsData.stock_pngs.length})`;
      list.appendChild(title);
      for (const p of state.assetsData.theme_pngs) {
        const row = document.createElement("div");
        row.className = "list-item";
        row.textContent = p;
        row.onclick = () => {
          $("inspectorBody").innerHTML = `<div class="field"><label>${escHtml(p)}</label><img src="/api/asset/${encodeURIComponent(state.currentTheme)}/${p}" style="max-width:100%;background:#000;border:1px solid #1e3f6e"/></div>`;
        };
        list.appendChild(row);
      }
    } else if (state.tab === "guide") {
      const p = document.createElement("div");
      p.className = "muted";
      p.textContent = "Modding guide, [F7] shortcuts, map_cards.toml schema, and 1-click recovery tips.";
      list.appendChild(p);
    }
  }

  function attachResizeHandles(box, getRect, onResize) {
    if (!onResize) return;
    box.querySelectorAll(".rh").forEach((el) => el.remove());
    ["nw", "n", "ne", "e", "se", "s", "sw", "w"].forEach((dir) => {
      const hdl = document.createElement("div");
      hdl.className = `rh ${dir}`;
      hdl.onmousedown = (ev) => {
        ev.stopPropagation();
        const startX = ev.clientX;
        const startY = ev.clientY;
        const orig = getRect();
        const moveFn = (mv) => {
          const dx = mv.clientX - startX;
          const dy = mv.clientY - startY;
          let nx = orig.x, ny = orig.y, nw = orig.w, nh = orig.h;
          if (dir.includes("e")) nw = Math.max(16, snap(orig.w + dx));
          if (dir.includes("s")) nh = Math.max(12, snap(orig.h + dy));
          if (dir.includes("w")) {
            const right = orig.x + orig.w;
            nx = Math.min(right - 16, snap(orig.x + dx));
            nw = right - nx;
          }
          if (dir.includes("n")) {
            const bottom = orig.y + orig.h;
            ny = Math.min(bottom - 12, snap(orig.y + dy));
            nh = bottom - ny;
          }
          box.style.left = `${nx}px`;
          box.style.top = `${ny}px`;
          box.style.width = `${nw}px`;
          box.style.height = `${nh}px`;
          onResize(nx, ny, nw, nh);
        };
        const upFn = () => {
          window.removeEventListener("mousemove", moveFn);
          window.removeEventListener("mouseup", upFn);
          renderInspector();
        };
        window.addEventListener("mousemove", moveFn);
        window.addEventListener("mouseup", upFn);
      };
      box.appendChild(hdl);
    });
  }

  function makeBox({ id, x, y, w, h, label, imgUrl, selected, isBackdrop, color, hidden, onSelect, onMove, onResize }) {
    const box = document.createElement("div");
    let cur = { x, y, w: Math.max(16, w), h: Math.max(12, h) };
    box.className = "widget-box" + (isBackdrop ? " is-backdrop" : "") + (selected ? " selected" : "") + (state.showOutlines ? "" : " hide-outlines");
    box.style.left = `${cur.x}px`;
    box.style.top = `${cur.y}px`;
    box.style.width = `${cur.w}px`;
    box.style.height = `${cur.h}px`;
    if (hidden) box.style.opacity = "0.28";
    if (color) box.style.color = `#${color.replace(/^#/, "").slice(-6)}`;
    if (imgUrl) {
      const img = document.createElement("img");
      img.src = imgUrl;
      img.onerror = () => img.remove();
      box.appendChild(img);
    }
    const lbl = document.createElement("span");
    lbl.className = "wlabel";
    lbl.textContent = label;
    box.appendChild(lbl);

    const wrappedResize = onResize ? (nx, ny, nw, nh) => {
      cur = { x: nx, y: ny, w: nw, h: nh };
      onResize(nx, ny, nw, nh);
    } : null;

    box.onmousedown = (ev) => {
      ev.stopPropagation();
      if (!box.classList.contains("selected")) {
        document.querySelectorAll("#stageCanvas .widget-box.selected").forEach((el) => {
          el.classList.remove("selected");
          el.querySelectorAll(".rh").forEach((r) => r.remove());
        });
        box.classList.add("selected");
        attachResizeHandles(box, () => ({ ...cur }), wrappedResize);
        onSelect();
        renderInspector();
      }
      const startX = ev.clientX;
      const startY = ev.clientY;
      const origX = cur.x;
      const origY = cur.y;
      const moveFn = (mv) => {
        const nx = snap(origX + (mv.clientX - startX));
        const ny = snap(origY + (mv.clientY - startY));
        cur.x = nx;
        cur.y = ny;
        box.style.left = `${nx}px`;
        box.style.top = `${ny}px`;
        onMove(nx, ny);
      };
      const upFn = () => {
        window.removeEventListener("mousemove", moveFn);
        window.removeEventListener("mouseup", upFn);
        renderInspector();
      };
      window.addEventListener("mousemove", moveFn);
      window.addEventListener("mouseup", upFn);
    };

    if (selected && wrappedResize) {
      attachResizeHandles(box, () => ({ ...cur }), wrappedResize);
    }
    return box;
  }

  function collectMenuPlacements(rootW, mapByName) {
    const results = [{ w: rootW, parentAccX: 0, parentAccY: 0, chX: 0, chY: 0, isBackdrop: true }];
    const visited = new Set([rootW.name]);
    function walk(parentW, accX, accY, depth) {
      if (depth > 4) return;
      for (const ch of parentW.children || []) {
        const cw = mapByName.get(ch.widget);
        if (!cw) continue;
        const cov = state.menuOverrides[cw.name] || {};
        const chX = ch.x || 0;
        const chY = ch.y || 0;
        const effX = cov.x !== undefined ? Number(cov.x) : chX;
        const effY = cov.y !== undefined ? Number(cov.y) : chY;
        const bx = accX + effX;
        const by = accY + effY;
        if (!visited.has(cw.name)) {
          visited.add(cw.name);
          results.push({ w: cw, parentAccX: accX, parentAccY: accY, chX, chY, isBackdrop: false });
        }
        walk(cw, bx, by, depth + 1);
      }
      if (parentW.description) {
        const dw = mapByName.get(parentW.description);
        if (dw) {
          const dov = state.menuOverrides[dw.name] || {};
          const effX = dov.x !== undefined ? Number(dov.x) : 0;
          const effY = dov.y !== undefined ? Number(dov.y) : 0;
          if (!visited.has(dw.name)) {
            visited.add(dw.name);
            results.push({ w: dw, parentAccX: accX, parentAccY: accY, chX: 0, chY: 0, isBackdrop: false });
          }
          walk(dw, accX + effX, accY + effY, depth + 1);
        }
      }
    }
    walk(rootW, 0, 0, 0);
    return results;
  }

  function renderCanvas() {
    const stage = $("stageCanvas");
    stage.innerHTML = "";
    stage.classList.toggle("grid-on", state.snapGrid);

    if (state.tab === "menus") {
      $("canvasModeLabel").textContent = "MENU CANVAS (640 x 480) - DRAG EDGES TO RESIZE";
      const sc = state.screens[state.selectedScreenIdx];
      if (!sc) return;
      const mapByName = new Map(Object.entries(state.allWidgets || {}));
      for (const w of sc.widgets) mapByName.set(w.name, w);
      const rootW = mapByName.get(sc.screen) || sc.widgets[0];
      const placements = collectMenuPlacements(rootW, mapByName);
      for (const entry of placements) {
        const w = entry.w;
        const ov = state.menuOverrides[w.name] || {};
        const leftVal = ov.left !== undefined ? Number(ov.left) : (w.left || 0);
        const topVal = ov.top !== undefined ? Number(ov.top) : (w.top || 0);
        const ox = entry.isBackdrop ? 0 : (ov.x !== undefined ? Number(ov.x) : entry.chX);
        const oy = entry.isBackdrop ? 0 : (ov.y !== undefined ? Number(ov.y) : entry.chY);
        const x = entry.parentAccX + ox + leftVal;
        const y = entry.parentAccY + oy + topVal;
        const width = ov.width !== undefined ? Number(ov.width) : w.width;
        const height = ov.height !== undefined ? Number(ov.height) : w.height;
        const png = ov.png || w.preview_png || w.png || "";
        const imgUrl = png ? `/api/asset/${encodeURIComponent(state.currentTheme)}/menus/${png}` : "";
        const hidden = ov.hidden !== undefined ? String(ov.hidden) === "true" : w.hidden;
        stage.appendChild(makeBox({
          id: w.name,
          x, y, w: width, h: height,
          label: entry.isBackdrop ? `[BACKDROP] ${w.name.split("/").pop()}` : (w.text || w.name.split("/").pop()),
          imgUrl,
          isBackdrop: entry.isBackdrop,
          color: ov.color || w.color,
          hidden,
          selected: state.selectedWidget === w.name,
          onSelect: () => { state.selectedWidget = w.name; },
          onMove: (nx, ny) => {
            const cur = state.menuOverrides[w.name] || { widget: w.name };
            if (entry.isBackdrop) {
              cur.left = nx;
              cur.top = ny;
            } else {
              cur.x = nx - entry.parentAccX - leftVal;
              cur.y = ny - entry.parentAccY - topVal;
            }
            state.menuOverrides[w.name] = cur;
          },
          onResize: (nx, ny, nw, nh) => {
            const cur = state.menuOverrides[w.name] || { widget: w.name };
            if (entry.isBackdrop) {
              cur.left = nx;
              cur.top = ny;
            } else {
              cur.x = nx - entry.parentAccX - leftVal;
              cur.y = ny - entry.parentAccY - topVal;
            }
            cur.width = nw;
            cur.height = nh;
            state.menuOverrides[w.name] = cur;
          },
        }));
      }
    } else if (state.tab === "maps") {
      $("canvasModeLabel").textContent = "MAP CARD LIVE PREVIEW (BOUND TO CANONICAL MAP ID)";
      const sel = state.mapCards.find((c) => c.map_id === state.selectedMapId) || state.mapCards[0];
      if (!sel) return;
      const box = document.createElement("div");
      box.className = "map-card-preview";
      const siblings = state.mapCards.filter((c) => c.category === sel.category).slice(0, 8);
      const rowsHtml = siblings.map((c) =>
        `<div class="mc-row${c.map_id === sel.map_id ? " active" : ""}">${escHtml(c.name || c.default_name)}</div>`
      ).join("");
      const imgUrl = sel.image
        ? `/api/asset/${encodeURIComponent(state.currentTheme)}/${sel.image}`
        : "";
      box.innerHTML = `
        <div class="mc-list-mock">${rowsHtml}</div>
        <div class="mc-right">
          ${imgUrl ? `<img class="mc-thumb" src="${imgUrl}" />` : `<div class="mc-thumb" style="display:flex;align-items:center;justify-content:center;color:#7ca4d4;font-size:11px;">Using Stock / .map Thumbnail</div>`}
          <div class="mc-title">${escHtml(sel.name || sel.default_name)}</div>
          <div class="mc-desc">${escHtml(sel.description || sel.default_description)}</div>
          <div class="muted">Canonical ID: <code>${escHtml(sel.map_id)}</code> (${escHtml(sel.category)})</div>
        </div>`;
      stage.appendChild(box);
    } else if (state.tab === "guide") {
      $("canvasModeLabel").textContent = "FABERCE MODDER GUIDE & BACKUP REFERENCE";
      const panel = document.createElement("div");
      panel.className = "guide-panel";
      const htmlLines = state.guideMarkdown.split("\n").map((ln) => {
        if (ln.startsWith("# ")) return `<h2>${escHtml(ln.slice(2))}</h2>`;
        if (ln.startsWith("## ")) return `<h3>${escHtml(ln.slice(3))}</h3>`;
        if (!ln.trim()) return "<br/>";
        return `<p>${escHtml(ln).replace(/`([^`]+)`/g, "<code>$1</code>")}</p>`;
      });
      panel.innerHTML = htmlLines.join("");
      stage.appendChild(panel);
    } else if (state.tab === "backdrops") {
      $("canvasModeLabel").textContent = "BACKDROPS, PLACEHOLDERS & SHARED MENU ART";
      const wrap = document.createElement("div");
      wrap.style.cssText = "padding:14px;height:100%;overflow-y:auto;";
      if (state.selectedBitmapName === "__map_placeholders__") {
        wrap.innerHTML = `<h3 style="margin:0 0 8px;font-size:13px;color:#ffcc33">Unknown / Custom Map &amp; Level Placeholders</h3>`;
        for (const mp of state.mapPlaceholders) {
          const tex = (state.hudData.textures || []).find((t) => t.tag === mp.tag && Number(t.bitmap) === Number(mp.bitmap));
          const card = document.createElement("div");
          card.className = "frame-card";
          card.innerHTML = `<div style="font-size:12px;font-weight:600">${mp.label}</div><div class="muted">${mp.tag} (frame ${mp.bitmap})</div>`;
          if (tex && tex.png) {
            const img = document.createElement("img");
            img.src = `/api/asset/${encodeURIComponent(state.currentTheme)}/${tex.png}`;
            card.appendChild(img);
            const p = document.createElement("div");
            p.className = "muted";
            p.textContent = `Override PNG: ${tex.png}`;
            card.appendChild(p);
          } else {
            const p = document.createElement("div");
            p.className = "muted";
            p.textContent = "Currently using stock placeholder image. Upload a PNG in the Inspector to replace it.";
            card.appendChild(p);
          }
          wrap.appendChild(card);
        }
      } else {
        const bm = state.bitmaps.find((b) => b.name === state.selectedBitmapName);
        if (bm) {
          wrap.innerHTML = `<h3 style="margin:0 0 8px;font-size:13px;color:#ffcc33">${bm.name} (${bm.frames.length} frames)</h3>`;
          for (const fr of bm.frames) {
            const ov = state.bitmapOverrides.find((o) => o.bitmap === bm.name && Number(o.frame) === Number(fr.index));
            const effPng = (ov && ov.png) || fr.png;
            const card = document.createElement("div");
            card.className = "frame-card";
            card.innerHTML = `<div style="font-size:12px;font-weight:600">Frame ${fr.index} (${fr.width}x${fr.height}) ${ov ? '<span class="anchor-tag">CUSTOM</span>' : ''}</div>`;
            if (effPng) {
              const img = document.createElement("img");
              img.src = `/api/asset/${encodeURIComponent(state.currentTheme)}/menus/${effPng}`;
              card.appendChild(img);
            }
            const cap = document.createElement("div");
            cap.className = "muted";
            cap.textContent = effPng || (fr.map ? `map tag: ${fr.map}[${fr.index}]` : "empty");
            card.appendChild(cap);
            wrap.appendChild(card);
          }
        }
      }
      stage.appendChild(wrap);
    } else if (state.tab === "hud") {
      $("canvasModeLabel").textContent = "HUD LAYOUT CANVAS (640 x 480 SAFE ZONE) - DRAG EDGES TO RESIZE";
      for (const el of state.hudData.elements) {
        const r = el.default_rect || [40, 40, 120, 40];
        const x = r[0] + (el.offset_x || 0);
        const y = r[1] + (el.offset_y || 0);
        const w = Math.round(r[2] * (el.scale || 1));
        const h = Math.round(r[3] * (el.scale || 1));
        stage.appendChild(makeBox({
          id: el.id, x, y, w, h,
          label: `${el.id} [${el.anchor}]`,
          color: el.tint,
          hidden: !el.visible,
          selected: state.selectedHudId === el.id,
          onSelect: () => { state.selectedHudId = el.id; },
          onMove: (nx, ny) => {
            el.offset_x = nx - r[0];
            el.offset_y = ny - r[1];
          },
          onResize: (nx, ny, nw, nh) => {
            el.offset_x = nx - r[0];
            el.offset_y = ny - r[1];
            const sc = Math.max(nw / r[2], nh / r[3]);
            el.scale = Math.max(0.25, Math.min(3.0, Number(sc.toFixed(2))));
          },
        }));
      }
    } else if (state.tab === "overlays") {
      $("canvasModeLabel").textContent = "OVERLAYS & SOCIAL CANVAS (640 x 480) - DRAG EDGES TO RESIZE";
      for (const el of state.overlayData.elements) {
        const isRel = !!(el.relative_offset && Array.isArray(el.default_rect));
        const dx0 = isRel ? el.default_rect[0] : 0;
        const dy0 = isRel ? el.default_rect[1] : 0;
        const dw = isRel ? el.default_rect[2] : 140;
        const dh = isRel ? el.default_rect[3] : 50;
        stage.appendChild(makeBox({
          id: el.id,
          x: dx0 + (el.x || 0), y: dy0 + (el.y || 0), w: el.width || dw, h: el.height || dh,
          label: el.id,
          color: el.text_color,
          hidden: !el.visible,
          selected: state.selectedOverlayId === el.id,
          onSelect: () => { state.selectedOverlayId = el.id; },
          onMove: (nx, ny) => { el.x = nx - dx0; el.y = ny - dy0; },
          onResize: (nx, ny, nw, nh) => { el.x = nx - dx0; el.y = ny - dy0; el.width = nw; el.height = nh; },
        }));
      }
    } else if (state.tab === "forge") {
      $("canvasModeLabel").textContent = "FORGE MODE UI CANVAS (640 x 480) - DRAG EDGES TO RESIZE";
      for (const a of state.forgeData.areas) {
        stage.appendChild(makeBox({
          id: a.id,
          x: a.x || 0, y: a.y || 0, w: a.width || 180, h: a.height || 80,
          label: a.id,
          imgUrl: a.use_image && a.background !== "none" ? `/api/asset/${encodeURIComponent(state.currentTheme)}/forge/${a.background}` : "",
          color: a.text_color,
          hidden: !a.visible,
          selected: state.selectedForgeId === a.id,
          onSelect: () => { state.selectedForgeId = a.id; },
          onMove: (nx, ny) => { a.x = nx; a.y = ny; },
          onResize: (nx, ny, nw, nh) => { a.x = nx; a.y = ny; a.width = nw; a.height = nh; },
        }));
      }
    }
  }

  function addUploadField(container, category, onUploaded) {
    const div = document.createElement("div");
    div.className = "field";
    div.innerHTML = `<label>Upload PNG (${category})</label><input type="file" accept=".png" />`;
    div.querySelector("input").onchange = async (ev) => {
      if (!ensureEditableThemeNotice()) return;
      const file = ev.target.files[0];
      if (!file) return;
      const buf = await file.arrayBuffer();
      let bin = "";
      new Uint8Array(buf).forEach((b) => (bin += String.fromCharCode(b)));
      const b64 = btoa(bin);
      const res = await api(`/api/theme/${encodeURIComponent(state.currentTheme)}/assets/upload`, {
        method: "POST",
        body: JSON.stringify({ category, filename: file.name, data_base64: b64 }),
      });
      setStatus(`Uploaded ${res.rel_path}`);
      if (onUploaded) onUploaded(res.rel_path, file.name);
      await loadCurrentThemeData();
    };
    container.appendChild(div);
  }

  function renderInspector() {
    const body = $("inspectorBody");
    body.innerHTML = "";
    if (state.tab === "menus" && state.selectedWidget) {
      const ov = state.menuOverrides[state.selectedWidget] || { widget: state.selectedWidget };
      body.innerHTML = `
        <div class="field"><label>Widget</label><input value="${ov.widget}" readonly /></div>
        <div class="field-row">
          <div class="field"><label>Offset X</label><input id="inpX" type="number" value="${ov.x ?? ""}" /></div>
          <div class="field"><label>Offset Y</label><input id="inpY" type="number" value="${ov.y ?? ""}" /></div>
        </div>
        <div class="field-row">
          <div class="field"><label>Left (X)</label><input id="inpLeft" type="number" value="${ov.left ?? ""}" /></div>
          <div class="field"><label>Top (Y)</label><input id="inpTop" type="number" value="${ov.top ?? ""}" /></div>
        </div>
        <div class="field-row">
          <div class="field"><label>Width</label><input id="inpW" type="number" value="${ov.width ?? ""}" /></div>
          <div class="field"><label>Height</label><input id="inpH" type="number" value="${ov.height ?? ""}" /></div>
        </div>
        <div class="field"><label>Color (#AARRGGBB)</label><input id="inpCol" value="${ov.color ?? ""}" placeholder="#FF2896FF" /></div>
        <div class="field"><label>PNG Override (under menus/)</label><input id="inpPng" value="${ov.png ?? ""}" placeholder="custom/logo.png" /></div>
        <div class="field"><label><input id="inpHid" type="checkbox" ${String(ov.hidden) === "true" ? "checked" : ""}/> Hidden</label></div>
        <button id="btnResetWidget" class="btn">Reset Widget Override</button>
      `;
      const sync = () => {
        const cur = state.menuOverrides[state.selectedWidget] || { widget: state.selectedWidget };
        if ($("inpX").value !== "") cur.x = Number($("inpX").value);
        else delete cur.x;
        if ($("inpY").value !== "") cur.y = Number($("inpY").value);
        else delete cur.y;
        if ($("inpLeft").value !== "") cur.left = Number($("inpLeft").value);
        if ($("inpTop").value !== "") cur.top = Number($("inpTop").value);
        if ($("inpW").value !== "") cur.width = Number($("inpW").value);
        if ($("inpH").value !== "") cur.height = Number($("inpH").value);
        if ($("inpCol").value.trim()) cur.color = $("inpCol").value.trim();
        if ($("inpPng").value.trim()) cur.png = $("inpPng").value.trim();
        cur.hidden = $("inpHid").checked;
        state.menuOverrides[state.selectedWidget] = cur;
        renderCanvas();
      };
      ["inpX", "inpY", "inpLeft", "inpTop", "inpW", "inpH", "inpCol", "inpPng", "inpHid"].forEach((id) => $(id).oninput = sync);
      $("btnResetWidget").onclick = () => { delete state.menuOverrides[state.selectedWidget]; renderAll(); };
      addUploadField(body, "menus/custom", (_, fname) => {
        const cur = state.menuOverrides[state.selectedWidget] || { widget: state.selectedWidget };
        cur.png = `custom/${fname}`;
        state.menuOverrides[state.selectedWidget] = cur;
      });
    } else if (state.tab === "backdrops") {
      if (state.selectedBitmapName === "__map_placeholders__") {
        body.innerHTML = `<p class="muted">Upload custom PNGs for Unknown / Custom Map thumbnails:</p>`;
        for (const mp of state.mapPlaceholders) {
          const box = document.createElement("div");
          box.className = "frame-card";
          box.innerHTML = `<div class="field"><label>${mp.label}</label></div>`;
          addUploadField(box, "hud/images", (_, fname) => {
            state.hudData.textures = (state.hudData.textures || []).filter(
              (t) => !(t.tag === mp.tag && Number(t.bitmap) === Number(mp.bitmap))
            );
            state.hudData.textures.push({
              tag: mp.tag, bitmap: mp.bitmap, png: `hud/images/${fname}`, match_stock_only: false,
            });
          });
          const rst = document.createElement("button");
          rst.className = "btn";
          rst.textContent = "Reset to Stock";
          rst.onclick = () => {
            state.hudData.textures = (state.hudData.textures || []).filter(
              (t) => !(t.tag === mp.tag && Number(t.bitmap) === Number(mp.bitmap))
            );
            renderAll();
          };
          box.appendChild(rst);
          body.appendChild(box);
        }
      } else {
        const bm = state.bitmaps.find((b) => b.name === state.selectedBitmapName);
        if (!bm) return;
        body.innerHTML = `<div class="field"><label>Shared Bitmap</label><input value="${bm.name}" readonly /></div>`;
        for (const fr of bm.frames) {
          const card = document.createElement("div");
          card.className = "frame-card";
          const existing = state.bitmapOverrides.find((o) => o.bitmap === bm.name && Number(o.frame) === Number(fr.index));
          card.innerHTML = `<div class="field"><label>Frame ${fr.index} (${fr.width}x${fr.height})</label><input value="${existing ? existing.png : fr.png}" readonly /></div>`;
          addUploadField(card, "menus/custom", (_, fname) => {
            state.bitmapOverrides = state.bitmapOverrides.filter(
              (o) => !(o.bitmap === bm.name && Number(o.frame) === Number(fr.index))
            );
            state.bitmapOverrides.push({ bitmap: bm.name, frame: fr.index, png: `custom/${fname}` });
          });
          if (existing) {
            const rst = document.createElement("button");
            rst.className = "btn";
            rst.textContent = "Reset Frame";
            rst.onclick = () => {
              state.bitmapOverrides = state.bitmapOverrides.filter(
                (o) => !(o.bitmap === bm.name && Number(o.frame) === Number(fr.index))
              );
              renderAll();
            };
            card.appendChild(rst);
          }
          body.appendChild(card);
        }
      }
    } else if (state.tab === "hud" && state.selectedHudId) {
      const el = state.hudData.elements.find((e) => e.id === state.selectedHudId);
      if (!el) return;
      body.innerHTML = `
        <div class="field"><label>HUD Element</label><input value="${el.id}" readonly /></div>
        <div class="field"><label>Anchor</label>
          <select id="hudAnc">
            ${["top_left", "top_right", "bottom_left", "bottom_right", "center"].map((a) => `<option ${el.anchor === a ? "selected" : ""}>${a}</option>`).join("")}
          </select>
        </div>
        <div class="field-row">
          <div class="field"><label>Offset X</label><input id="hudX" type="number" value="${el.offset_x}" /></div>
          <div class="field"><label>Offset Y</label><input id="hudY" type="number" value="${el.offset_y}" /></div>
        </div>
        <div class="field-row">
          <div class="field"><label>Scale</label><input id="hudSc" type="number" step="0.05" value="${el.scale}" /></div>
          <div class="field"><label>Tint (#AARRGGBB)</label><input id="hudTint" value="${el.tint || ""}" /></div>
        </div>
        <div class="field"><label><input id="hudVis" type="checkbox" ${el.visible ? "checked" : ""}/> Visible</label></div>
      `;
      const sync = () => {
        el.anchor = $("hudAnc").value;
        el.offset_x = Number($("hudX").value || 0);
        el.offset_y = Number($("hudY").value || 0);
        el.scale = Number($("hudSc").value || 1);
        el.tint = $("hudTint").value.trim();
        el.visible = $("hudVis").checked;
        renderCanvas();
      };
      ["hudAnc", "hudX", "hudY", "hudSc", "hudTint", "hudVis"].forEach((id) => $(id).oninput = sync);
      addUploadField(body, "hud/images");
    } else if (state.tab === "overlays" && state.selectedOverlayId) {
      const el = state.overlayData.elements.find((e) => e.id === state.selectedOverlayId);
      if (!el) return;
      body.innerHTML = `
        <div class="field"><label>Overlay Element</label><input value="${el.id}" readonly /></div>
        <div class="field-row">
          <div class="field"><label>X</label><input id="ovX" type="number" value="${el.x}" /></div>
          <div class="field"><label>Y</label><input id="ovY" type="number" value="${el.y}" /></div>
        </div>
        <div class="field-row">
          <div class="field"><label>Width</label><input id="ovW" type="number" value="${el.width}" /></div>
          <div class="field"><label>Height</label><input id="ovH" type="number" value="${el.height}" /></div>
        </div>
        <div class="field"><label>Side (Social)</label><select id="ovSide"><option value="">default</option><option value="left" ${el.side === "left" ? "selected" : ""}>left</option><option value="right" ${el.side === "right" ? "selected" : ""}>right</option></select></div>
        <div class="field"><label>BG Color</label><input id="ovBg" value="${el.bg_color || ""}" /></div>
        <div class="field"><label>Text Color</label><input id="ovTc" value="${el.text_color || ""}" /></div>
        <div class="field"><label><input id="ovVis" type="checkbox" ${el.visible ? "checked" : ""}/> Visible</label></div>
      `;
      const sync = () => {
        el.x = Number($("ovX").value || 0);
        el.y = Number($("ovY").value || 0);
        el.width = Number($("ovW").value || 100);
        el.height = Number($("ovH").value || 40);
        el.side = $("ovSide").value;
        el.bg_color = $("ovBg").value.trim();
        el.text_color = $("ovTc").value.trim();
        el.visible = $("ovVis").checked;
        renderCanvas();
      };
      ["ovX", "ovY", "ovW", "ovH", "ovSide", "ovBg", "ovTc", "ovVis"].forEach((id) => $(id).oninput = sync);
      addUploadField(body, "social");
    } else if (state.tab === "forge" && state.selectedForgeId) {
      const a = state.forgeData.areas.find((x) => x.id === state.selectedForgeId);
      if (!a) return;
      body.innerHTML = `
        <div class="field"><label>Forge Area</label><input value="${a.id}" readonly /></div>
        <div class="field"><label>Text Color</label><input id="fgTc" value="${a.text_color}" /></div>
        <div class="field"><label>BG Color</label><input id="fgBg" value="${a.bg_color}" /></div>
        <div class="field"><label>Border Color</label><input id="fgBc" value="${a.border_color}" /></div>
        <div class="field"><label>Background PNG</label><input id="fgPng" value="${a.background}" /></div>
        <div class="field"><label><input id="fgVis" type="checkbox" ${a.visible ? "checked" : ""}/> Visible</label></div>
      `;
      const sync = () => {
        a.text_color = $("fgTc").value.trim();
        a.bg_color = $("fgBg").value.trim();
        a.border_color = $("fgBc").value.trim();
        a.background = $("fgPng").value.trim();
        a.visible = $("fgVis").checked;
        renderCanvas();
      };
      ["fgTc", "fgBg", "fgBc", "fgPng", "fgVis"].forEach((id) => $(id).oninput = sync);
      addUploadField(body, "forge");
    } else if (state.tab === "colors") {
      const m = state.manifest;
      const cols = m.colors || {};
      const ml = m.menu_layouts || (m.sections && m.sections.menu_layouts) || {};
      const opts = (choices, cur) =>
        choices.map((v) => `<option value="${v}" ${(cur || "inherit") === v ? "selected" : ""}>${v.toUpperCase()}</option>`).join("");
      const modeChoices = ["inherit", "classic", "modern"];
      const stripChoices = ["inherit", "original", "filmstrip"];
      const thumbChoices = ["inherit", "default", "original"];
      body.innerHTML = `
        <div class="field"><label>Theme Name</label><input id="mName" value="${m.name || ""}" /></div>
        <div class="field"><label>Author</label><input id="mAuth" value="${m.author || ""}" /></div>
        <div class="field"><label>Inherits From</label><input id="mInh" value="${m.inherits || "default"}" /></div>
        <div class="field"><label>Accent Color</label><input id="cAcc" value="${cols.accent || ""}" placeholder="#FF2896FF" /></div>
        <div class="field"><label>Panel Fill</label><input id="cFill" value="${cols.panel_fill || ""}" placeholder="#BF0A2649" /></div>
        <div class="field"><label>Panel Bottom</label><input id="cBot" value="${cols.panel_bottom || ""}" placeholder="#BF050D1C" /></div>
        <hr style="border-color:#1e3554;margin:10px 0;" />
        <div class="field"><label><strong>Linked Custom UI Map (Auto-Activated &amp; Bundled)</strong></label></div>
        <div class="field"><label>UI Map</label>
          <select id="mUiMap">
            <option value="">Default (Stock ui.map — never bundled)</option>
            ${(state.uiMaps || []).map((um) => `<option value="${escHtml(um.id)}" ${(m.ui_map === um.id || m.ui_map === um.path_rel) ? "selected" : ""}>${escHtml(um.label)}</option>`).join("")}
            ${m.ui_map && !(state.uiMaps || []).some((um) => um.id === m.ui_map || um.path_rel === m.ui_map) ? `<option value="${escHtml(m.ui_map)}" selected>${escHtml(m.ui_map)} (configured)</option>` : ""}
          </select>
        </div>
        <div class="field"><label>UI Style</label>
          <select id="mUiStyle">
            ${["auto", "map", "opence"].map((st) => `<option value="${st}" ${(m.ui_style || "auto") === st ? "selected" : ""}>${st.toUpperCase()}</option>`).join("")}
          </select>
        </div>
        <div class="field" style="display:flex;flex-direction:column;gap:6px;">
          <button id="btnBundleUiMap" class="btn btn-gold" type="button">Bundle Map into Theme Folder</button>
          <span class="muted" id="uiMapBundleStatus">${m.ui_map ? (m.ui_map_bundled ? `Bundled inside theme/maps/ (${((m.ui_map_size_bytes || 0) / (1024 * 1024)).toFixed(1)} MB) — auto-included in ZIP exports.` : `Linked to ${escHtml(m.ui_map)} — will be auto-bundled on Export ZIP.`) : "No custom UI map linked (uses stock Xbox ui.map)."}</span>
        </div>
        <hr style="border-color:#1e3554;margin:10px 0;" />
        <div class="field"><label><strong>Per-Menu Layout Overrides ([menu_layouts])</strong></label></div>
        <div class="field"><label>Server Browser</label><select id="mlBrowser">${opts(modeChoices, ml.server_browser)}</select></div>
        <div class="field"><label>Pregame Lobby</label><select id="mlLobby">${opts(modeChoices, ml.lobby)}</select></div>
        <div class="field"><label>Map Vote</label><select id="mlMapVote">${opts(modeChoices, ml.map_vote)}</select></div>
        <div class="field"><label>Map &amp; Gametype</label><select id="mlMapSel">${opts(modeChoices, ml.map_selection)}</select></div>
        <div class="field"><label>Video Settings</label><select id="mlVideo">${opts(modeChoices, ml.video_settings)}</select></div>
        <div class="field"><label>Map List Style</label><select id="mlStrip">${opts(stripChoices, ml.map_selection_layout)}</select></div>
        <div class="field"><label>Map Thumbnails</label><select id="mlThumb">${opts(thumbChoices, ml.map_thumbnail_style)}</select></div>
      `;
      const sync = () => {
        m.name = $("mName").value;
        m.author = $("mAuth").value;
        m.inherits = $("mInh").value;
        m.ui_map = $("mUiMap").value;
        m.ui_style = $("mUiStyle").value === "auto" ? "" : $("mUiStyle").value;
        m.colors = { ...cols, accent: $("cAcc").value.trim(), panel_fill: $("cFill").value.trim(), panel_bottom: $("cBot").value.trim() };
        m.menu_layouts = {
          server_browser: $("mlBrowser").value,
          lobby: $("mlLobby").value,
          map_vote: $("mlMapVote").value,
          map_selection: $("mlMapSel").value,
          video_settings: $("mlVideo").value,
          map_selection_layout: $("mlStrip").value,
          map_thumbnail_style: $("mlThumb").value,
        };
        m.sections = { ...(m.sections || {}), menu_layouts: { ...m.menu_layouts } };
      };
      ["mName", "mAuth", "mInh", "cAcc", "cFill", "cBot"].forEach((id) => $(id).oninput = sync);
      ["mUiMap", "mUiStyle", "mlBrowser", "mlLobby", "mlMapVote", "mlMapSel", "mlVideo", "mlStrip", "mlThumb"].forEach((id) => $(id).onchange = sync);
      $("btnBundleUiMap").onclick = async () => {
        if (!ensureEditableThemeNotice()) return;
        const tid = encodeURIComponent(state.currentTheme);
        const selMap = $("mUiMap").value;
        const selStyle = $("mUiStyle").value === "auto" ? "" : $("mUiStyle").value;
        setStatus(selMap ? `Bundling ${selMap} into theme folder...` : "Unlinking custom UI map...");
        const res = await api(`/api/theme/${tid}/bundle-ui-map`, {
          method: "POST",
          body: JSON.stringify({ ui_map: selMap, ui_style: selStyle }),
        });
        setStatus(res.message || "Updated linked UI map!");
        await loadCurrentThemeData();
      };
    } else if (state.tab === "maps") {
      const sel = state.mapCards.find((c) => c.map_id === state.selectedMapId);
      if (!sel) {
        body.innerHTML = `<p class="muted">Select a map from the sidebar to customize its title, description, and preview picture.</p>`;
        return;
      }
      body.innerHTML = `
        <div class="field"><label>Canonical Map ID</label><input value="${escHtml(sel.map_id)} (${escHtml(sel.category)})" readonly /></div>
        <div class="field"><label>Display Name (Default: ${escHtml(sel.default_name)})</label><input id="mcName" value="${escHtml(sel.name)}" placeholder="${escHtml(sel.default_name)}" /></div>
        <div class="field"><label>Description</label><textarea id="mcDesc" rows="5" placeholder="${escHtml(sel.default_description)}">${escHtml(sel.description)}</textarea></div>
        <div class="field"><label>Image Path</label><input id="mcImg" value="${escHtml(sel.image)}" placeholder="03_menu_screens_and_maps/map_cards/${escHtml(sel.map_id)}.png" /></div>
        <div class="field"><label>Upload Preview Picture (.png)</label><input id="mcFile" type="file" accept=".png" /></div>
        <div class="field-row">
          <button id="btnSaveMapCard" class="btn btn-gold">Save Map Card</button>
          <button id="btnRevertMapCard" class="btn">Revert to Stock</button>
        </div>
      `;
      $("mcName").oninput = () => { sel.name = $("mcName").value; sel.customized = !!(sel.name || sel.description || sel.image); renderCanvas(); };
      $("mcDesc").oninput = () => { sel.description = $("mcDesc").value; sel.customized = !!(sel.name || sel.description || sel.image); renderCanvas(); };
      $("mcImg").oninput = () => { sel.image = $("mcImg").value.trim(); sel.customized = !!(sel.name || sel.description || sel.image); renderCanvas(); };
      $("btnSaveMapCard").onclick = async () => {
        if (!ensureEditableThemeNotice()) return;
        const tid = encodeURIComponent(state.currentTheme);
        await api(`/api/theme/${tid}/map-cards/${encodeURIComponent(sel.map_id)}`, {
          method: "PUT",
          body: JSON.stringify({ name: sel.name, description: sel.description, image: sel.image }),
        });
        setStatus(`Saved map card [${sel.map_id}] & triggered hot-reload!`);
        await loadCurrentThemeData();
      };
      $("btnRevertMapCard").onclick = async () => {
        if (!ensureEditableThemeNotice()) return;
        const tid = encodeURIComponent(state.currentTheme);
        await api(`/api/theme/${tid}/map-cards/${encodeURIComponent(sel.map_id)}`, { method: "DELETE" });
        setStatus(`Reverted map card [${sel.map_id}] to stock!`);
        await loadCurrentThemeData();
      };
      $("mcFile").onchange = async (ev) => {
        if (!ensureEditableThemeNotice()) return;
        const file = ev.target.files[0];
        if (!file) return;
        const buf = await file.arrayBuffer();
        let bin = "";
        new Uint8Array(buf).forEach((b) => (bin += String.fromCharCode(b)));
        const tid = encodeURIComponent(state.currentTheme);
        await api(`/api/theme/${tid}/map-cards/${encodeURIComponent(sel.map_id)}/image`, {
          method: "POST",
          body: JSON.stringify({ data_base64: btoa(bin) }),
        });
        setStatus(`Updated preview image for [${sel.map_id}]!`);
        await loadCurrentThemeData();
      };
    }
  }

  async function saveCurrentTab() {
    if (!ensureEditableThemeNotice()) return;
    const tid = encodeURIComponent(state.currentTheme);
    setStatus("Saving...");
    await Promise.all([
      api(`/api/theme/${tid}/manifest`, { method: "PUT", body: JSON.stringify(state.manifest) }),
      api(`/api/theme/${tid}/menus/overrides`, {
        method: "PUT",
        body: JSON.stringify({
          overrides: Object.values(state.menuOverrides),
          bitmap_overrides: state.bitmapOverrides,
        }),
      }),
      api(`/api/theme/${tid}/hud`, { method: "PUT", body: JSON.stringify(state.hudData) }),
      api(`/api/theme/${tid}/overlays`, { method: "PUT", body: JSON.stringify(state.overlayData) }),
      api(`/api/theme/${tid}/forge`, { method: "PUT", body: JSON.stringify(state.forgeData) }),
    ]);
    await api("/api/reload", { method: "POST", body: "{}" });
    if (state.tab === "maps" && state.selectedMapId) {
      const sel = state.mapCards.find((c) => c.map_id === state.selectedMapId);
      if (sel) {
        await api(`/api/theme/${tid}/map-cards/${encodeURIComponent(sel.map_id)}`, {
          method: "PUT",
          body: JSON.stringify({ name: sel.name, description: sel.description, image: sel.image }),
        });
      }
    }
    setStatus("Saved all theme files & triggered FaberCE hot-reload!");
  }

  document.querySelectorAll(".tab").forEach((btn) => {
    btn.onclick = () => {
      document.querySelectorAll(".tab").forEach((b) => b.classList.remove("active"));
      btn.classList.add("active");
      state.tab = btn.dataset.tab;
      renderAll();
    };
  });

  $("themeSelect").onchange = async (e) => {
    state.currentTheme = e.target.value;
    await loadCurrentThemeData();
  };
  $("chkSnapGrid").onchange = (e) => { state.snapGrid = e.target.checked; renderCanvas(); };
  $("chkShowBoxes").onchange = (e) => { state.showOutlines = e.target.checked; renderCanvas(); };

  $("btnNewTheme").onclick = async () => {
    const id = prompt("New theme folder ID (letters, numbers, _, -):", "my_custom_theme");
    if (!id) return;
    const res = await api("/api/themes/create", { method: "POST", body: JSON.stringify({ id, name: id }) });
    await loadThemes(res.id);
  };
  $("btnCloneTheme").onclick = async () => {
    const newId = prompt(`Clone "${state.currentTheme}" to new theme ID:`, `${state.currentTheme}_custom`);
    if (!newId) return;
    const res = await api("/api/themes/clone", { method: "POST", body: JSON.stringify({ source_id: state.currentTheme, new_id: newId }) });
    await loadThemes(res.id);
  };
  $("btnRestoreBackup").onclick = async () => {
    if (!ensureEditableThemeNotice()) return;
    const tid = encodeURIComponent(state.currentTheme);
    await api(`/api/theme/${tid}/restore-backup`, { method: "POST", body: "{}" });
    setStatus(`Restored last good backup for '${state.currentTheme}'!`);
    await loadCurrentThemeData();
  };
  $("btnExportZip").onclick = () => {
    if (!ensureEditableThemeNotice()) return;
    setStatus(state.manifest.ui_map ? `Exporting '${state.currentTheme}.zip' (auto-bundling linked UI map)...` : `Exporting '${state.currentTheme}.zip'...`);
    window.location.href = `/api/theme/${encodeURIComponent(state.currentTheme)}/export-zip`;
  };
  $("inpImportZip").onchange = async (ev) => {
    const file = ev.target.files[0];
    if (!file) return;
    const buf = await file.arrayBuffer();
    let bin = "";
    const bytes = new Uint8Array(buf);
    for (let i = 0; i < bytes.length; i += 0x8000) {
      bin += String.fromCharCode.apply(null, bytes.subarray(i, i + 0x8000));
    }
    const hint = file.name.replace(/\.zip$/i, "");
    const res = await api("/api/themes/import-zip", {
      method: "POST",
      body: JSON.stringify({ theme_id: hint, filename: file.name, data_base64: btoa(bin) }),
    });
    const bm = (res.bundled_ui_maps && res.bundled_ui_maps.length) ? ` (with ${res.bundled_ui_maps.join(", ")})` : "";
    setStatus(`Imported theme '${res.id}' from ZIP${bm}!`);
    await loadThemes(res.id);
  };
  $("btnActivateTheme").onclick = async () => {
    await api("/api/themes/activate", { method: "POST", body: JSON.stringify({ id: state.currentTheme }) });
    await loadThemes(state.currentTheme);
    setStatus(`Activated '${state.currentTheme}' in config.toml & triggered FaberCE reload!`);
  };
  $("btnSaveReload").onclick = saveCurrentTab;
  $("btnSelectBackdrop").onclick = () => {
    if (state.tab !== "menus") {
      document.querySelectorAll(".tab").forEach((b) => b.classList.toggle("active", b.dataset.tab === "menus"));
      state.tab = "menus";
    }
    const sc = state.screens[state.selectedScreenIdx];
    if (sc && sc.widgets.length) {
      const rootW = sc.widgets.find((w) => w.name === sc.screen) || sc.widgets[0];
      state.selectedWidget = rootW.name;
      renderAll();
    }
  };

  loadThemes().catch((err) => setStatus(`Error: ${err.message}`));
})();
