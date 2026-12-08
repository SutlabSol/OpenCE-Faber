(() => {
  const state = {
    themes: [],
    activeTheme: "default",
    currentTheme: "default",
    tab: "menus",
    snapGrid: true,
    showOutlines: true,
    screens: [],
    selectedScreenIdx: 0,
    menuOverrides: {}, // widgetName -> override dict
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
    menuFilter: "",
    drag: null,
  };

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
    const [manifest, menus, hud, overlays, forge, fonts, assets] = await Promise.all([
      api(`/api/theme/${tid}/manifest`),
      api(`/api/theme/${tid}/menus`),
      api(`/api/theme/${tid}/hud`),
      api(`/api/theme/${tid}/overlays`),
      api(`/api/theme/${tid}/forge`),
      api(`/api/theme/${tid}/fonts`),
      api(`/api/theme/${tid}/assets`),
    ]);
    state.manifest = manifest;
    state.screens = menus.screens || [];
    state.menuOverrides = {};
    for (const ov of menus.overrides || []) {
      if (ov.widget) state.menuOverrides[ov.widget] = ov;
    }
    state.hudData = hud;
    state.overlayData = overlays;
    state.forgeData = forge;
    state.fontsData = fonts;
    state.assetsData = assets;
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
      state.screens.forEach((sc, idx) => {
        if (q && !sc.screen.toLowerCase().includes(q) && !sc.file.toLowerCase().includes(q)) return;
        const item = document.createElement("div");
        item.className = "list-item" + (idx === state.selectedScreenIdx ? " active" : "");
        item.textContent = sc.file.replace(/^ce\//, "").replace(/\.xml$/, "");
        item.onclick = () => {
          state.selectedScreenIdx = idx;
          state.selectedWidget = null;
          renderAll();
        };
        list.appendChild(item);
      });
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
          $("inspectorBody").innerHTML = `<div class="field"><label>${p}</label><img src="/api/asset/${encodeURIComponent(state.currentTheme)}/${p}" style="max-width:100%;background:#000;border:1px solid #1e3f6e"/></div>`;
        };
        list.appendChild(row);
      }
    }
  }

  function makeBox({ id, x, y, w, h, label, imgUrl, selected, color, hidden, onSelect, onMove, onResize }) {
    const box = document.createElement("div");
    box.className = "widget-box" + (selected ? " selected" : "") + (state.showOutlines ? "" : " hide-outlines");
    box.style.left = `${x}px`;
    box.style.top = `${y}px`;
    box.style.width = `${Math.max(12, w)}px`;
    box.style.height = `${Math.max(12, h)}px`;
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

    box.onmousedown = (ev) => {
      ev.stopPropagation();
      onSelect();
      const startX = ev.clientX;
      const startY = ev.clientY;
      const origX = x;
      const origY = y;
      const moveFn = (mv) => {
        const nx = snap(origX + (mv.clientX - startX));
        const ny = snap(origY + (mv.clientY - startY));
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

    if (selected && onResize) {
      const hdl = document.createElement("div");
      hdl.className = "resize-handle";
      hdl.onmousedown = (ev) => {
        ev.stopPropagation();
        const startX = ev.clientX;
        const startY = ev.clientY;
        const origW = w;
        const origH = h;
        const moveFn = (mv) => {
          const nw = Math.max(12, snap(origW + (mv.clientX - startX)));
          const nh = Math.max(12, snap(origH + (mv.clientY - startY)));
          box.style.width = `${nw}px`;
          box.style.height = `${nh}px`;
          onResize(nw, nh);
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
    }
    return box;
  }

  function renderCanvas() {
    const stage = $("stageCanvas");
    stage.innerHTML = "";
    stage.classList.toggle("grid-on", state.snapGrid);

    if (state.tab === "menus") {
      $("canvasModeLabel").textContent = "MENU CANVAS (640 x 480)";
      const sc = state.screens[state.selectedScreenIdx];
      if (!sc) return;
      const mapByName = new Map(sc.widgets.map((w) => [w.name, w]));
      const rootW = mapByName.get(sc.screen) || sc.widgets[0];
      const childPlacements = [];
      for (const ch of rootW.children || []) {
        const w = mapByName.get(ch.widget);
        if (w) childPlacements.push({ w, x: ch.x + (w.x_off || 0), y: ch.y + (w.y_off || 0) });
      }
      if (!childPlacements.length) {
        for (const w of sc.widgets) {
          if (w !== rootW) childPlacements.push({ w, x: w.left || 0, y: w.top || 0 });
        }
      }
      for (const entry of childPlacements) {
        const w = entry.w;
        const ov = state.menuOverrides[w.name] || {};
        const x = ov.left !== undefined ? Number(ov.left) : entry.x;
        const y = ov.top !== undefined ? Number(ov.top) : entry.y;
        const width = ov.width !== undefined ? Number(ov.width) : w.width;
        const height = ov.height !== undefined ? Number(ov.height) : w.height;
        const png = ov.png || w.png || (w.bitmap ? `${w.bitmap}.png` : "");
        const imgUrl = png ? `/api/asset/${encodeURIComponent(state.currentTheme)}/menus/${png}` : "";
        const hidden = ov.hidden !== undefined ? String(ov.hidden) === "true" : w.hidden;
        stage.appendChild(makeBox({
          id: w.name,
          x, y, w: width, h: height,
          label: w.text || w.name.split("/").pop(),
          imgUrl,
          color: ov.color || w.color,
          hidden,
          selected: state.selectedWidget === w.name,
          onSelect: () => { state.selectedWidget = w.name; renderCanvas(); renderInspector(); },
          onMove: (nx, ny) => {
            const cur = state.menuOverrides[w.name] || { widget: w.name };
            cur.left = nx; cur.top = ny;
            state.menuOverrides[w.name] = cur;
          },
          onResize: (nw, nh) => {
            const cur = state.menuOverrides[w.name] || { widget: w.name };
            cur.width = nw; cur.height = nh;
            state.menuOverrides[w.name] = cur;
          },
        }));
      }
    } else if (state.tab === "hud") {
      $("canvasModeLabel").textContent = "HUD LAYOUT CANVAS (640 x 480 SAFE ZONE)";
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
          onSelect: () => { state.selectedHudId = el.id; renderAll(); },
          onMove: (nx, ny) => {
            el.offset_x = nx - r[0];
            el.offset_y = ny - r[1];
          },
        }));
      }
    } else if (state.tab === "overlays") {
      $("canvasModeLabel").textContent = "OVERLAYS & SOCIAL CANVAS (640 x 480)";
      for (const el of state.overlayData.elements) {
        stage.appendChild(makeBox({
          id: el.id,
          x: el.x || 0, y: el.y || 0, w: el.width || 140, h: el.height || 50,
          label: el.id,
          color: el.text_color,
          hidden: !el.visible,
          selected: state.selectedOverlayId === el.id,
          onSelect: () => { state.selectedOverlayId = el.id; renderAll(); },
          onMove: (nx, ny) => { el.x = nx; el.y = ny; },
          onResize: (nw, nh) => { el.width = nw; el.height = nh; },
        }));
      }
    } else if (state.tab === "forge") {
      $("canvasModeLabel").textContent = "FORGE MODE UI CANVAS (640 x 480)";
      for (const a of state.forgeData.areas) {
        stage.appendChild(makeBox({
          id: a.id,
          x: a.x || 0, y: a.y || 0, w: a.width || 180, h: a.height || 80,
          label: a.id,
          imgUrl: a.use_image && a.background !== "none" ? `/api/asset/${encodeURIComponent(state.currentTheme)}/forge/${a.background}` : "",
          color: a.text_color,
          hidden: !a.visible,
          selected: state.selectedForgeId === a.id,
          onSelect: () => { state.selectedForgeId = a.id; renderAll(); },
          onMove: (nx, ny) => { a.x = nx; a.y = ny; },
          onResize: (nw, nh) => { a.width = nw; a.height = nh; },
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
      ["inpLeft", "inpTop", "inpW", "inpH", "inpCol", "inpPng", "inpHid"].forEach((id) => $(id).oninput = sync);
      $("btnResetWidget").onclick = () => { delete state.menuOverrides[state.selectedWidget]; renderAll(); };
      addUploadField(body, "menus/custom", (_, fname) => {
        const cur = state.menuOverrides[state.selectedWidget] || { widget: state.selectedWidget };
        cur.png = `custom/${fname}`;
        state.menuOverrides[state.selectedWidget] = cur;
      });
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
      body.innerHTML = `
        <div class="field"><label>Theme Name</label><input id="mName" value="${m.name || ""}" /></div>
        <div class="field"><label>Author</label><input id="mAuth" value="${m.author || ""}" /></div>
        <div class="field"><label>Inherits From</label><input id="mInh" value="${m.inherits || "default"}" /></div>
        <div class="field"><label>Accent Color</label><input id="cAcc" value="${cols.accent || ""}" placeholder="#FF2896FF" /></div>
        <div class="field"><label>Panel Fill</label><input id="cFill" value="${cols.panel_fill || ""}" placeholder="#BF0A2649" /></div>
        <div class="field"><label>Panel Bottom</label><input id="cBot" value="${cols.panel_bottom || ""}" placeholder="#BF050D1C" /></div>
      `;
      const sync = () => {
        m.name = $("mName").value;
        m.author = $("mAuth").value;
        m.inherits = $("mInh").value;
        m.colors = { ...cols, accent: $("cAcc").value.trim(), panel_fill: $("cFill").value.trim(), panel_bottom: $("cBot").value.trim() };
      };
      ["mName", "mAuth", "mInh", "cAcc", "cFill", "cBot"].forEach((id) => $(id).oninput = sync);
    }
  }

  async function saveCurrentTab() {
    if (!ensureEditableThemeNotice()) return;
    const tid = encodeURIComponent(state.currentTheme);
    setStatus("Saving...");
    await Promise.all([
      api(`/api/theme/${tid}/manifest`, { method: "PUT", body: JSON.stringify(state.manifest) }),
      api(`/api/theme/${tid}/menus/overrides`, { method: "PUT", body: JSON.stringify({ overrides: Object.values(state.menuOverrides) }) }),
      api(`/api/theme/${tid}/hud`, { method: "PUT", body: JSON.stringify(state.hudData) }),
      api(`/api/theme/${tid}/overlays`, { method: "PUT", body: JSON.stringify(state.overlayData) }),
      api(`/api/theme/${tid}/forge`, { method: "PUT", body: JSON.stringify(state.forgeData) }),
    ]);
    await api("/api/reload", { method: "POST", body: "{}" });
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
  $("btnActivateTheme").onclick = async () => {
    await api("/api/themes/activate", { method: "POST", body: JSON.stringify({ id: state.currentTheme }) });
    await loadThemes(state.currentTheme);
    setStatus(`Activated '${state.currentTheme}' in config.toml & triggered FaberCE reload!`);
  };
  $("btnSaveReload").onclick = saveCurrentTab;

  loadThemes().catch((err) => setStatus(`Error: ${err.message}`));
})();
