/* ==========================================================================
   EASTER EGG: Academic Tarot Persona · 3D Flip Theater & 6-Axis Radar
   - Triggers: Moon-Phase Button, Alt+T, Konami Code (↑↑↓↓←→←→BA),
               Brand 5-click, Student Detail Crest double-click / Gold Seal
   - Data: Live C++ JSON API (/api/tarot_all, /api/tarot?sid=...)
   - Features: Blind 3-Card Spread, 3D Spring Flip, Holographic Foil Tilt,
               Golden Stardust Canvas Burst, Interactive 6-Axis SVG Radar,
               Optional WebAudio Crystal Chime, One-Click HiDPI PNG Export
   ========================================================================== */
(function () {
  "use strict";

  var state = {
    open: false,
    mode: "spread", // "spread" | "reveal"
    totalCount: 0,
    spread: [],
    roster: [],
    current: null,
    flipped: false,
    soundOn: true,
    rafId: 0,
    particles: []
  };

  var ART_MAP = {
    sovereign: "/assets/img/tarot-sovereign.jpg",
    stargazer: "/assets/img/tarot-stargazer.jpg",
    blade: "/assets/img/tarot-blade.jpg",
    phoenix: "/assets/img/tarot-phoenix.jpg",
    sentinel: "/assets/img/tarot-sovereign.jpg",
    seeker: "/assets/img/tarot-stargazer.jpg"
  };

  // ---------- Optional WebAudio Crystal Chime ----------
  var audioCtx = null;
  function playChime(tier) {
    if (!state.soundOn) return;
    try {
      var AC = window.AudioContext || window.webkitAudioContext;
      if (!AC) return;
      if (!audioCtx) audioCtx = new AC();
      if (audioCtx.state === "suspended") audioCtx.resume();
      var notes = (tier === "UR" || tier === "SSR")
        ? [523.25, 659.25, 783.99, 1046.5, 1318.5]
        : [440, 554.37, 659.25, 880];
      var now = audioCtx.currentTime;
      notes.forEach(function (freq, idx) {
        var osc = audioCtx.createOscillator();
        var gain = audioCtx.createGain();
        osc.type = "sine";
        osc.frequency.setValueAtTime(freq, now + idx * 0.065);
        gain.gain.setValueAtTime(0.0001, now + idx * 0.065);
        gain.gain.exponentialRampToValueAtTime(0.055, now + idx * 0.065 + 0.025);
        gain.gain.exponentialRampToValueAtTime(0.0001, now + idx * 0.065 + 0.65);
        osc.connect(gain);
        gain.connect(audioCtx.destination);
        osc.start(now + idx * 0.065);
        osc.stop(now + idx * 0.065 + 0.7);
      });
    } catch (e) {}
  }

  // ---------- Ambient Stardust & Golden Burst Canvas ----------
  var canvas = null, ctx = null;
  function resizeCanvas() {
    if (!canvas) return;
    canvas.width = window.innerWidth;
    canvas.height = window.innerHeight;
  }

  function spawnAmbient() {
    state.particles = [];
    for (var i = 0; i < 65; i++) {
      state.particles.push({
        x: Math.random() * window.innerWidth,
        y: Math.random() * window.innerHeight,
        vx: (Math.random() - 0.5) * 0.35,
        vy: -0.15 - Math.random() * 0.35,
        r: 0.8 + Math.random() * 2.0,
        a: 0.25 + Math.random() * 0.55,
        gold: Math.random() > 0.32,
        burst: false,
        life: 1
      });
    }
  }

  function spawnBurst(cx, cy, intense) {
    var count = intense ? 80 : 42;
    for (var i = 0; i < count; i++) {
      var ang = Math.random() * Math.PI * 2;
      var spd = (intense ? 2.2 : 1.5) + Math.random() * (intense ? 6.5 : 4.2);
      state.particles.push({
        x: cx,
        y: cy,
        vx: Math.cos(ang) * spd,
        vy: Math.sin(ang) * spd - 1.2,
        r: 1.4 + Math.random() * 2.8,
        a: 1,
        gold: Math.random() > 0.2,
        burst: true,
        life: 1
      });
    }
  }

  function tickParticles() {
    if (!state.open || !ctx || !canvas) return;
    ctx.clearRect(0, 0, canvas.width, canvas.height);
    for (var i = state.particles.length - 1; i >= 0; i--) {
      var p = state.particles[i];
      p.x += p.vx;
      p.y += p.vy;
      if (p.burst) {
        p.vx *= 0.965;
        p.vy = p.vy * 0.965 + 0.055;
        p.life -= 0.017;
        if (p.life <= 0) { state.particles.splice(i, 1); continue; }
      } else {
        if (p.y < -10) { p.y = canvas.height + 10; p.x = Math.random() * canvas.width; }
        if (p.x < -10) p.x = canvas.width + 10;
        if (p.x > canvas.width + 10) p.x = -10;
      }
      var alpha = p.burst ? p.life : p.a;
      ctx.beginPath();
      ctx.arc(p.x, p.y, p.r, 0, Math.PI * 2);
      ctx.fillStyle = p.gold
        ? ("rgba(247, 217, 139, " + alpha.toFixed(3) + ")")
        : ("rgba(94, 234, 212, " + alpha.toFixed(3) + ")");
      ctx.fill();
    }
    state.rafId = requestAnimationFrame(tickParticles);
  }

  // ---------- 6-Axis Interactive SVG Radar Chart ----------
  function buildRadarSvg(dims) {
    var size = 230, cx = 115, cy = 115, maxR = 76;
    var rings = [0.25, 0.5, 0.75, 1.0];
    var n = dims.length;
    var pt = function (i, ratio) {
      var a = -Math.PI / 2 + (Math.PI * 2 * i) / n;
      return [cx + Math.cos(a) * maxR * ratio, cy + Math.sin(a) * maxR * ratio];
    };

    var svg = '<svg width="' + size + '" height="' + size + '" viewBox="0 0 ' + size + ' ' + size + '" class="tarot-radar">';
    svg += '<defs>' +
      '<linearGradient id="radarGrad" x1="0%" y1="0%" x2="100%" y2="100%">' +
      '  <stop offset="0%" stop-color="#2dd4bf" stop-opacity="0.52"/>' +
      '  <stop offset="100%" stop-color="#e6bd70" stop-opacity="0.46"/>' +
      '</linearGradient>' +
      '</defs>';

    // Concentric hexagonal rings
    rings.forEach(function (r) {
      var pts = [];
      for (var i = 0; i < n; i++) {
        var p = pt(i, r);
        pts.push(p[0].toFixed(1) + "," + p[1].toFixed(1));
      }
      svg += '<polygon points="' + pts.join(" ") + '" fill="none" stroke="rgba(255,255,255,0.11)" stroke-width="1"/>';
    });

    // Axes & labels
    for (var i = 0; i < n; i++) {
      var outer = pt(i, 1);
      var lbl = pt(i, 1.24);
      svg += '<line x1="' + cx + '" y1="' + cy + '" x2="' + outer[0].toFixed(1) + '" y2="' + outer[1].toFixed(1) + '" stroke="rgba(255,255,255,0.1)" stroke-width="1"/>';
      svg += '<text x="' + lbl[0].toFixed(1) + '" y="' + (lbl[1] + 4).toFixed(1) + '" text-anchor="middle" fill="#c7d5e8" font-size="11" font-weight="600">' + escHtml(dims[i].name) + '</text>';
    }

    // Data polygon
    var dataPts = [];
    var dots = "";
    for (var j = 0; j < n; j++) {
      var ratio = Math.max(0.12, Math.min(1, dims[j].val / 100));
      var dp = pt(j, ratio);
      dataPts.push(dp[0].toFixed(1) + "," + dp[1].toFixed(1));
      dots += '<circle cx="' + dp[0].toFixed(1) + '" cy="' + dp[1].toFixed(1) + '" r="3.6" fill="#fae0a8" stroke="#080d17" stroke-width="1.5"><title>' + escHtml(dims[j].name) + ': ' + dims[j].val + '</title></circle>';
    }
    svg += '<polygon points="' + dataPts.join(" ") + '" fill="url(#radarGrad)" stroke="#fae0a8" stroke-width="1.8"/>';
    svg += dots;
    svg += '</svg>';
    return svg;
  }

  function escHtml(s) {
    return String(s == null ? "" : s)
      .replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
      .replace(/"/g, "&quot;");
  }

  // ---------- Build Modal DOM ----------
  var overlay = null;
  function ensureDom() {
    if (overlay) return;
    overlay = document.createElement("div");
    overlay.className = "tarot-overlay";
    overlay.id = "tarotOverlay";
    overlay.innerHTML =
      '<canvas id="tarotCanvas"></canvas>' +
      '<div class="tarot-shell">' +
      '  <div class="tarot-topbar">' +
      '    <div class="tarot-heading">' +
      '      <span class="tarot-kicker">EASTER EGG · ACADEMIC ARCANA</span>' +
      '      <h2>☽ 学业人物志 · 命运塔罗剧场</h2>' +
      '    </div>' +
      '    <div class="tarot-top-controls">' +
      '      <input type="search" class="tarot-search" id="tarotSearch" placeholder="🔍 搜索全校姓名 / 学号 / 班级 / 原型…">' +
      '      <button type="button" class="tarot-mode-pill" id="btnModeSpread">✦ 命运盲盒三选一</button>' +
      '      <button type="button" class="tarot-mode-pill" id="btnModeReveal">◈ 人物志精览</button>' +
      '      <button type="button" class="tarot-mode-pill" id="btnSoundToggle">🔊 音效开</button>' +
      '      <button type="button" class="tarot-close" id="btnTarotClose" title="关闭 (ESC)">✕</button>' +
      '    </div>' +
      '  </div>' +
      '  <div id="tarotBody"></div>' +
      '  <div class="tarot-roster" id="tarotRoster"></div>' +
      '</div>';
    document.body.appendChild(overlay);

    canvas = document.getElementById("tarotCanvas");
    ctx = canvas.getContext("2d");
    window.addEventListener("resize", resizeCanvas);

    document.getElementById("btnTarotClose").addEventListener("click", closeTheater);
    document.getElementById("btnModeSpread").addEventListener("click", function () {
      state.mode = "spread";
      refreshSpread();
    });
    document.getElementById("btnModeReveal").addEventListener("click", function () {
      state.mode = "reveal";
      if (!state.current && state.roster.length) state.current = state.roster[0];
      renderTheater();
    });
    document.getElementById("btnSoundToggle").addEventListener("click", function () {
      state.soundOn = !state.soundOn;
      this.textContent = state.soundOn ? "🔊 音效开" : "🔇 静音";
    });

    var searchTimer = null;
    var searchEl = document.getElementById("tarotSearch");
    searchEl.addEventListener("input", function () {
      var q = searchEl.value.trim();
      clearTimeout(searchTimer);
      searchTimer = setTimeout(function () {
        fetch("/api/tarot_all?limit=30&q=" + encodeURIComponent(q), { credentials: "same-origin" })
          .then(function (r) { return r.json(); })
          .then(function (data) {
            state.totalCount = data.total || state.totalCount;
            state.roster = data.students || [];
            renderRosterStrip();
            if (q && state.roster.length === 1) {
              selectStudentObj(state.roster[0], true);
            }
          })
          .catch(function () {});
      }, 220);
    });

    overlay.addEventListener("click", function (e) {
      if (e.target === overlay) closeTheater();
    });
  }

  function closeTheater() {
    if (!overlay) return;
    state.open = false;
    overlay.classList.remove("open");
    cancelAnimationFrame(state.rafId);
  }

  function renderRosterStrip() {
    var box = document.getElementById("tarotRoster");
    if (!box) return;
    if (!state.roster.length) { box.innerHTML = ""; return; }
    var html = "";
    state.roster.forEach(function (st) {
      var active = state.current && state.current.sid === st.sid && state.mode === "reveal";
      html += '<button type="button" class="roster-pill' + (active ? ' on' : '') + '" data-sid="' + escHtml(st.sid) + '">' +
        '<span>' + escHtml(st.name) + '</span>' +
        '<span class="roster-tier">' + escHtml(st.tier) + '</span>' +
        '</button>';
    });
    box.innerHTML = html;
    box.querySelectorAll(".roster-pill").forEach(function (btn) {
      btn.addEventListener("click", function () {
        var sid = btn.getAttribute("data-sid");
        selectStudentBySid(sid, true);
      });
    });
  }

  function selectStudentObj(found, autoFlip) {
    if (!found) return;
    state.current = found;
    state.mode = "reveal";
    state.flipped = false;
    renderTheater();
    if (autoFlip) {
      setTimeout(function () { flipCurrentCard(true); }, 120);
    }
  }

  function selectStudentBySid(sid, autoFlip) {
    var found = state.roster.find(function (x) { return x.sid === sid; }) ||
                state.spread.find(function (x) { return x.sid === sid; });
    if (found) {
      selectStudentObj(found, autoFlip);
      return;
    }
    fetch("/api/tarot?sid=" + encodeURIComponent(sid), { credentials: "same-origin" })
      .then(function (r) { return r.ok ? r.json() : null; })
      .then(function (st) {
        if (st && st.sid) selectStudentObj(st, autoFlip);
      })
      .catch(function () {});
  }

  function refreshSpread() {
    fetch("/api/tarot_all?limit=24", { credentials: "same-origin" })
      .then(function (r) { return r.json(); })
      .then(function (data) {
        state.totalCount = data.total || 0;
        state.spread = data.spread || [];
        if (!document.getElementById("tarotSearch").value.trim()) {
          state.roster = data.students || [];
        }
        renderTheater();
      })
      .catch(function () { renderTheater(); });
  }

  function flipCurrentCard(forceFront) {
    var card3d = document.getElementById("tarotCard3d");
    if (!card3d) return;
    state.flipped = (typeof forceFront === "boolean") ? forceFront : !state.flipped;
    card3d.classList.toggle("flipped", state.flipped);
    if (state.flipped && state.current) {
      var rect = card3d.getBoundingClientRect();
      var intense = (state.current.tier === "UR" || state.current.tier === "SSR");
      spawnBurst(rect.left + rect.width / 2, rect.top + rect.height / 2, intense);
      playChime(state.current.tier);
    }
  }

  function renderTheater() {
    document.getElementById("btnModeSpread").classList.toggle("on", state.mode === "spread");
    document.getElementById("btnModeReveal").classList.toggle("on", state.mode === "reveal");
    var body = document.getElementById("tarotBody");

    if (!state.roster.length) {
      body.innerHTML = '<div class="card" style="text-align:center;padding:48px">暂无学生数据，请先在学生管理中添加学生。</div>';
      return;
    }

    if (state.mode === "spread") {
      var picks = (state.spread && state.spread.length) ? state.spread.slice(0, 3) : state.roster.slice(0, Math.min(3, state.roster.length));
      var labels = ["Ⅰ · 启明之签", "Ⅱ · 星轨之签", "Ⅲ · 破晓之签"];
      var cardsHtml = "";
      picks.forEach(function (st, idx) {
        cardsHtml += '<div class="spread-card" data-pick="' + escHtml(st.sid) + '">' +
          '<div class="spread-card-label">' + labels[idx] + '</div></div>';
      });
      body.innerHTML =
        '<div class="tarot-spread-stage">' +
        '  <div class="spread-hint">✦ 已接入全校 ' + (state.totalCount || state.roster.length) + ' 名同学真实星盘 · 轻触下方任意牌背盲抽，或在右上角搜索指定姓名/学号 ✦</div>' +
        '  <div class="spread-fan">' + cardsHtml + '</div>' +
        '</div>';
      body.querySelectorAll(".spread-card").forEach(function (el) {
        el.addEventListener("click", function () {
          var sid = el.getAttribute("data-pick");
          selectStudentBySid(sid, true);
        });
      });
      renderRosterStrip();
      return;
    }

    var st = state.current || state.roster[0];
    state.current = st;
    var art = ART_MAP[st.artKey] || ART_MAP.sovereign;
    var dims = [
      { name: "学术高度", val: st.dims.academic },
      { name: "登峰潜能", val: st.dims.peak },
      { name: "稳健定力", val: st.dims.stability },
      { name: "涉猎广度", val: st.dims.breadth },
      { name: "履约执行", val: st.dims.execution },
      { name: "综合锋芒", val: st.dims.rankPower }
    ];

    var dimChips = "";
    dims.forEach(function (d) {
      dimChips += '<div class="dim-chip">' +
        '<div class="dim-chip-head"><span>' + d.name + '</span><b>' + d.val + '</b></div>' +
        '<div class="dim-mini-bar"><i style="width:' + d.val + '%"></i></div>' +
        '</div>';
    });

    var tagsHtml = "";
    (st.tags || []).forEach(function (t) {
      tagsHtml += '<span class="tarot-tag">✦ ' + escHtml(t) + '</span>';
    });

    body.innerHTML =
      '<div class="tarot-reveal-grid">' +
      '  <div class="tarot-card-scene" id="tarotScene" title="点击翻转塔罗牌 / 移动鼠标体验全息反光">' +
      '    <div class="tarot-card-3d' + (state.flipped ? ' flipped' : '') + '" id="tarotCard3d">' +
      '      <div class="tarot-face tarot-back">' +
      '        <span class="tarot-back-tip">✦ 点击翻开人物志 ✦</span>' +
      '      </div>' +
      '      <div class="tarot-face tarot-front tier-' + escHtml(st.tier) + '">' +
      '        <div class="tarot-art-bg" style="background-image:url(\'' + art + '\')"></div>' +
      '        <div class="tarot-art-scrim"></div>' +
      '        <div class="tarot-inner-frame"></div>' +
      '        <div class="tarot-foil" id="tarotFoil"></div>' +
      '        <div class="tarot-front-top">' +
      '          <span class="tarot-roman">' + escHtml(st.roman) + '</span>' +
      '          <span class="tarot-tier">' + escHtml(st.tier) + ' · ' + escHtml(st.tierName) + '</span>' +
      '        </div>' +
      '        <div class="tarot-front-bottom">' +
      '          <div class="tarot-arcana-en">' + escHtml(st.arcanaEn) + '</div>' +
      '          <div class="tarot-arcana-cn">' + escHtml(st.arcanaCn) + '</div>' +
      '          <div class="tarot-stu-line">' + escHtml(st.name) + ' · ' + escHtml(st.cls) + '</div>' +
      '          <div class="tarot-power-bar">综合灵力 <b>' + st.power + '</b> · 均分 ' + escHtml(st.avgText) + '</div>' +
      '        </div>' +
      '      </div>' +
      '    </div>' +
      '  </div>' +
      '  <div class="tarot-analysis">' +
      '    <div class="tarot-radar-row">' +
      '      <div class="radar-wrap">' + buildRadarSvg(dims) + '</div>' +
      '      <div class="dim-list">' + dimChips + '</div>' +
      '    </div>' +
      '    <div class="tarot-quote">' +
      '      <div class="tarot-quote-label">✦ 导师人物志评语 · C++ 实时推演</div>' +
      '      <div>' + escHtml(st.commentary) + '</div>' +
      '    </div>' +
      '    <div class="tarot-tags">' + tagsHtml + '</div>' +
      '    <div class="tarot-ops">' +
      '      <button type="button" class="btn gold" id="btnExportPng">📸 导出高清纪念卡 (PNG)</button>' +
      '      <button type="button" class="btn gray" id="btnFlipToggle">🔄 翻转正/背面</button>' +
      '      <button type="button" class="btn gray" id="btnDrawAnother">🎲 随机再抽一签</button>' +
      '      <a class="btn gray" href="/stu_detail?sid=' + encodeURIComponent(st.sid) + '">📄 查看成绩档案</a>' +
      '    </div>' +
      '  </div>' +
      '</div>';

    // Bind interactive 3D holographic tilt & click flip
    var scene = document.getElementById("tarotScene");
    var card3d = document.getElementById("tarotCard3d");
    var foil = document.getElementById("tarotFoil");
    scene.addEventListener("click", function () { flipCurrentCard(); });
    scene.addEventListener("mousemove", function (e) {
      var r = scene.getBoundingClientRect();
      var px = (e.clientX - r.left) / r.width;
      var py = (e.clientY - r.top) / r.height;
      var rx = (0.5 - py) * 16;
      var ry = (px - 0.5) * 16;
      var baseY = state.flipped ? 180 : 0;
      card3d.style.transition = "transform 0.12s ease-out";
      card3d.style.transform = "rotateX(" + rx.toFixed(1) + "deg) rotateY(" + (baseY + ry).toFixed(1) + "deg)";
      if (foil) {
        foil.style.setProperty("--fx", (px * 100).toFixed(1) + "%");
        foil.style.setProperty("--fy", (py * 100).toFixed(1) + "%");
      }
    });
    scene.addEventListener("mouseleave", function () {
      card3d.style.transition = "transform .75s cubic-bezier(.22, 1, .36, 1)";
      card3d.style.transform = state.flipped ? "rotateY(180deg)" : "rotateY(0deg)";
    });

    document.getElementById("btnFlipToggle").addEventListener("click", function () { flipCurrentCard(); });
    document.getElementById("btnDrawAnother").addEventListener("click", function () {
      state.mode = "spread";
      refreshSpread();
    });
    document.getElementById("btnExportPng").addEventListener("click", function () {
      exportTarotPoster(st, dims, art);
    });

    renderRosterStrip();
  }

  // ---------- HiDPI Collectible PNG Poster Export ----------
  function exportTarotPoster(st, dims, artUrl) {
    if (window.cineToast) window.cineToast("✦ 正在铸造高清黑金纪念卡 PNG…", 2200);
    var img = new Image();
    img.crossOrigin = "anonymous";
    img.onload = function () { drawAndDownloadPoster(st, dims, img); };
    img.onerror = function () { drawAndDownloadPoster(st, dims, null); };
    img.src = artUrl;
  }

  function wrapText(ctx2, text, x, y, maxW, lineH) {
    var line = "";
    var cy = y;
    for (var i = 0; i < text.length; i++) {
      var test = line + text[i];
      if (ctx2.measureText(test).width > maxW && line.length > 0) {
        ctx2.fillText(line, x, cy);
        line = text[i];
        cy += lineH;
      } else {
        line = test;
      }
    }
    if (line) ctx2.fillText(line, x, cy);
    return cy;
  }

  function drawAndDownloadPoster(st, dims, artImg) {
    var W = 1200, H = 760;
    var c = document.createElement("canvas");
    c.width = W; c.height = H;
    var g = c.getContext("2d");

    // Obsidian luxury backdrop
    var bg = g.createLinearGradient(0, 0, W, H);
    bg.addColorStop(0, "#05080f");
    bg.addColorStop(0.55, "#0b1222");
    bg.addColorStop(1, "#070a12");
    g.fillStyle = bg;
    g.fillRect(0, 0, W, H);

    // Subtle gold radial glow
    var glow = g.createRadialGradient(300, 360, 40, 300, 360, 460);
    glow.addColorStop(0, "rgba(230, 189, 112, 0.22)");
    glow.addColorStop(1, "rgba(230, 189, 112, 0)");
    g.fillStyle = glow;
    g.fillRect(0, 0, W, H);

    // Outer double gold frame
    g.strokeStyle = "rgba(230, 189, 112, 0.55)";
    g.lineWidth = 2;
    g.strokeRect(24, 24, W - 48, H - 48);
    g.strokeStyle = "rgba(255, 255, 255, 0.12)";
    g.lineWidth = 1;
    g.strokeRect(34, 34, W - 68, H - 68);

    // Left Card Artwork Box
    var cx = 66, cy = 66, cw = 410, ch = 628;
    g.save();
    g.beginPath();
    g.roundRect(cx, cy, cw, ch, 24);
    g.clip();
    if (artImg) {
      var scale = Math.max(cw / artImg.width, ch / artImg.height);
      var dw = artImg.width * scale, dh = artImg.height * scale;
      g.drawImage(artImg, cx + (cw - dw) / 2, cy + (ch - dh) / 2, dw, dh);
    } else {
      g.fillStyle = "#0e1526";
      g.fillRect(cx, cy, cw, ch);
    }
    var scrim = g.createLinearGradient(0, cy, 0, cy + ch);
    scrim.addColorStop(0, "rgba(5,8,15,0.65)");
    scrim.addColorStop(0.35, "rgba(5,8,15,0.12)");
    scrim.addColorStop(0.7, "rgba(5,8,15,0.58)");
    scrim.addColorStop(1, "rgba(5,8,15,0.96)");
    g.fillStyle = scrim;
    g.fillRect(cx, cy, cw, ch);
    g.restore();

    g.strokeStyle = "#e6bd70";
    g.lineWidth = 2.5;
    g.beginPath();
    g.roundRect(cx, cy, cw, ch, 24);
    g.stroke();

    // Card typography
    g.fillStyle = "#fae0a8";
    g.font = "700 20px Georgia, serif";
    g.fillText(st.roman + "   ·   " + st.tier + " " + st.tierName, cx + 26, cy + 48);

    g.textAlign = "center";
    g.fillStyle = "#e6bd70";
    g.font = "700 14px sans-serif";
    g.fillText(st.arcanaEn.toUpperCase(), cx + cw / 2, cy + ch - 118);

    g.fillStyle = "#ffffff";
    g.font = "700 34px 'Microsoft YaHei', serif";
    g.fillText(st.arcanaCn, cx + cw / 2, cy + ch - 76);

    g.fillStyle = "#fae0a8";
    g.font = "600 18px 'Microsoft YaHei', sans-serif";
    g.fillText(st.name + " · " + st.cls + " (" + st.sid + ")", cx + cw / 2, cy + ch - 38);

    // Right Info Panel
    g.textAlign = "left";
    var rx = 526;
    g.fillStyle = "#e6bd70";
    g.font = "700 14px sans-serif";
    g.fillText("ACADEMIC ARCANA · 学生信息管理系统 暗夜映画典藏版", rx, 102);

    g.fillStyle = "#ffffff";
    g.font = "700 32px 'Microsoft YaHei', sans-serif";
    g.fillText(st.name + " 的学业人物志", rx, 148);

    g.fillStyle = "#9aa9bc";
    g.font = "500 16px 'Microsoft YaHei', sans-serif";
    g.fillText("综合灵力：" + st.power + "    |    平均分：" + st.avgText + "    |    全校排位：" + st.rankText, rx, 184);

    // Draw 6-Axis Radar on Canvas
    var rcx = rx + 145, rcy = 345, rMax = 104, n = dims.length;
    [0.25, 0.5, 0.75, 1].forEach(function (ratio) {
      g.beginPath();
      for (var i = 0; i < n; i++) {
        var a = -Math.PI / 2 + (Math.PI * 2 * i) / n;
        var px = rcx + Math.cos(a) * rMax * ratio;
        var py = rcy + Math.sin(a) * rMax * ratio;
        if (i === 0) g.moveTo(px, py); else g.lineTo(px, py);
      }
      g.closePath();
      g.strokeStyle = "rgba(255,255,255,0.14)";
      g.lineWidth = 1;
      g.stroke();
    });
    g.beginPath();
    for (var k = 0; k < n; k++) {
      var ak = -Math.PI / 2 + (Math.PI * 2 * k) / n;
      var rv = Math.max(0.12, dims[k].val / 100);
      var pxk = rcx + Math.cos(ak) * rMax * rv;
      var pyk = rcy + Math.sin(ak) * rMax * rv;
      if (k === 0) g.moveTo(pxk, pyk); else g.lineTo(pxk, pyk);
    }
    g.closePath();
    g.fillStyle = "rgba(45, 212, 191, 0.32)";
    g.fill();
    g.strokeStyle = "#fae0a8";
    g.lineWidth = 2.4;
    g.stroke();

    g.textAlign = "center";
    g.fillStyle = "#dbe7f6";
    g.font = "600 14px 'Microsoft YaHei', sans-serif";
    for (var m = 0; m < n; m++) {
      var am = -Math.PI / 2 + (Math.PI * 2 * m) / n;
      g.fillText(dims[m].name + " " + dims[m].val, rcx + Math.cos(am) * (rMax + 26), rcy + Math.sin(am) * (rMax + 22) + 5);
    }

    // Stat Bars beside radar
    g.textAlign = "left";
    var bx = rx + 335, by = 248;
    dims.forEach(function (d, idx) {
      var y = by + idx * 36;
      g.fillStyle = "#c7d5e8";
      g.font = "500 14px 'Microsoft YaHei', sans-serif";
      g.fillText(d.name, bx, y);
      g.fillStyle = "#fae0a8";
      g.font = "700 14px sans-serif";
      g.fillText(String(d.val), bx + 230, y);
      g.fillStyle = "rgba(255,255,255,0.1)";
      g.fillRect(bx, y + 8, 255, 6);
      var barG = g.createLinearGradient(bx, 0, bx + 255, 0);
      barG.addColorStop(0, "#2dd4bf");
      barG.addColorStop(1, "#e6bd70");
      g.fillStyle = barG;
      g.fillRect(bx, y + 8, 255 * (d.val / 100), 6);
    });

    // Commentary Box
    g.fillStyle = "rgba(230, 189, 112, 0.1)";
    g.strokeStyle = "rgba(230, 189, 112, 0.35)";
    g.lineWidth = 1.2;
    g.beginPath();
    g.roundRect(rx, 505, 610, 146, 16);
    g.fill();
    g.stroke();

    g.fillStyle = "#e6bd70";
    g.font = "700 14px 'Microsoft YaHei', sans-serif";
    g.fillText("✦ 导师人物志评语", rx + 22, 536);

    g.fillStyle = "#f3ead8";
    g.font = "500 17px 'Microsoft YaHei', sans-serif";
    wrapText(g, st.commentary, rx + 22, 572, 566, 28);

    // Tags footer
    g.fillStyle = "#5eead4";
    g.font = "600 14px 'Microsoft YaHei', sans-serif";
    g.fillText((st.tags || []).map(function (t) { return "✦ " + t; }).join("    "), rx, 686);

    var a = document.createElement("a");
    a.download = "学业人物志_" + st.name + "_" + st.tier + ".png";
    a.href = c.toDataURL("image/png");
    a.click();
    if (window.cineToast) window.cineToast("📸 已导出高清纪念卡：" + a.download, 2800);
  }

  // ---------- Public Opener ----------
  function openTarotTheater(opts) {
    opts = opts || {};
    ensureDom();
    state.open = true;
    state.mode = opts.sid ? "reveal" : (opts.mode || "spread");
    state.flipped = false;
    overlay.classList.add("open");
    resizeCanvas();
    spawnAmbient();
    cancelAnimationFrame(state.rafId);
    tickParticles();

    document.getElementById("tarotBody").innerHTML =
      '<div style="text-align:center;padding:80px 0;color:#fae0a8;letter-spacing:2px">✦ 正在由 C++ 引擎实时演算六维学业星象… ✦</div>';

    fetch("/api/tarot_all?limit=24", { credentials: "same-origin" })
      .then(function (r) {
        if (!r.ok) throw new Error("HTTP " + r.status);
        return r.json();
      })
      .then(function (data) {
        state.totalCount = (data && data.total) ? data.total : 0;
        state.spread = (data && data.spread) ? data.spread : [];
        state.roster = (data && data.students) ? data.students : [];
        if (opts.sid) {
          selectStudentBySid(opts.sid, true);
        } else {
          if (state.roster.length && !state.current) state.current = state.roster[0];
          renderTheater();
        }
      })
      .catch(function (err) {
        document.getElementById("tarotBody").innerHTML =
          '<div class="card tip-danger">无法加载人物志数据：' + escHtml(err.message) + '</div>';
      });
  }

  window.openTarotTheater = openTarotTheater;

  // ---------- Global Easter-Egg Triggers ----------
  var konami = ["ArrowUp","ArrowUp","ArrowDown","ArrowDown","ArrowLeft","ArrowRight","ArrowLeft","ArrowRight","b","a"];
  var kIdx = 0;

  document.addEventListener("keydown", function (e) {
    if (e.key === "Escape" && state.open) {
      closeTheater();
      return;
    }
    if (e.altKey && (e.key === "t" || e.key === "T")) {
      e.preventDefault();
      if (state.open) closeTheater();
      else openTarotTheater({ mode: "spread" });
      return;
    }
    var expected = konami[kIdx];
    var pressed = e.key.length === 1 ? e.key.toLowerCase() : e.key;
    if (pressed === expected) {
      kIdx++;
      if (kIdx === konami.length) {
        kIdx = 0;
        if (window.cineToast) window.cineToast("✦ KONAMI 暗号激活 · 命运塔罗牌阵已开启！", 2600);
        openTarotTheater({ mode: "spread" });
      }
    } else {
      kIdx = (pressed === konami[0]) ? 1 : 0;
    }
  });

  document.addEventListener("DOMContentLoaded", function () {
    // Bind any element with [data-open-tarot]
    document.querySelectorAll("[data-open-tarot]").forEach(function (el) {
      el.addEventListener("click", function () {
        var sid = el.getAttribute("data-tarot-sid") || "";
        openTarotTheater(sid ? { sid: sid } : { mode: "spread" });
      });
    });

    // Double-click student crest on /stu_detail to summon personal tarot card
    var crest = document.getElementById("stuCrestSecret");
    if (crest) {
      crest.addEventListener("dblclick", function () {
        var sid = crest.getAttribute("data-sid");
        if (sid) openTarotTheater({ sid: sid });
      });
    }
  });
})();
