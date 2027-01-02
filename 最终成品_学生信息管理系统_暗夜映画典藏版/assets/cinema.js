/* ==========================================================================
   Cinema Micro-Interactions Engine (cinema.js)
   - Cursor ambient spotlight & specular border glow
   - 3D micro-parallax tilt on KPI stat cards
   - Smooth count-up animation for KPI numbers
   - Tactile button ripple effect
   - Glassmorphic confirmation dialog (replacing native window.confirm)
   - Brand emblem 5-click Easter-egg shortcut + Toast notification
   ========================================================================== */
(function () {
  "use strict";

  // 1. Toast helper (shared with tarot.js)
  var toastTimer = null;
  function showToast(msg, duration) {
    var el = document.getElementById("cineToast");
    if (!el) {
      el = document.createElement("div");
      el.id = "cineToast";
      el.className = "cine-toast";
      document.body.appendChild(el);
    }
    el.textContent = msg;
    el.classList.add("show");
    clearTimeout(toastTimer);
    toastTimer = setTimeout(function () {
      el.classList.remove("show");
    }, duration || 2800);
  }
  window.cineToast = showToast;

  // 2. Ambient cursor spotlight on glass cards
  document.addEventListener("mousemove", function (e) {
    var cards = document.querySelectorAll(".card");
    for (var i = 0; i < cards.length; i++) {
      var r = cards[i].getBoundingClientRect();
      cards[i].style.setProperty("--mx", (e.clientX - r.left) + "px");
      cards[i].style.setProperty("--my", (e.clientY - r.top) + "px");
    }
  }, { passive: true });

  // 3. Subtle 3D parallax tilt on stat KPI cards
  function initTiltCards() {
    var stats = document.querySelectorAll(".stat");
    stats.forEach(function (card) {
      card.addEventListener("mousemove", function (e) {
        var r = card.getBoundingClientRect();
        var px = (e.clientX - r.left) / r.width;
        var py = (e.clientY - r.top) / r.height;
        var rx = (0.5 - py) * 9;
        var ry = (px - 0.5) * 9;
        card.style.setProperty("--mx", (e.clientX - r.left) + "px");
        card.style.setProperty("--my", (e.clientY - r.top) + "px");
        card.style.transform = "perspective(700px) rotateX(" + rx.toFixed(2) + "deg) rotateY(" + ry.toFixed(2) + "deg) translateY(-3px)";
      });
      card.addEventListener("mouseleave", function () {
        card.style.transform = "";
      });
    });
  }

  // 4. Smooth ease-out count-up animation for numeric KPIs
  function initCountUp() {
    var nums = document.querySelectorAll(".stat .n");
    nums.forEach(function (el) {
      var raw = (el.textContent || "").trim();
      var match = raw.match(/^(-?\d+(?:\.\d+)?)(%?)$/);
      if (!match) return;
      var target = parseFloat(match[1]);
      var suffix = match[2] || "";
      var decimals = (match[1].indexOf(".") >= 0) ? (match[1].split(".")[1].length) : 0;
      if (isNaN(target) || target === 0) return;

      var start = performance.now();
      var dur = 680;
      function tick(now) {
        var p = Math.min(1, (now - start) / dur);
        var eased = 1 - Math.pow(1 - p, 3);
        var val = target * eased;
        el.textContent = (decimals > 0 ? val.toFixed(decimals) : Math.round(val).toString()) + suffix;
        if (p < 1) requestAnimationFrame(tick);
        else el.textContent = raw;
      }
      requestAnimationFrame(tick);
    });
  }

  // 5. Tactile button ripple
  document.addEventListener("click", function (e) {
    var btn = e.target.closest(".btn, .tarot-portal-btn, .moon-chip");
    if (!btn) return;
    var r = btn.getBoundingClientRect();
    var size = Math.max(r.width, r.height);
    var rip = document.createElement("span");
    rip.className = "ripple";
    rip.style.width = rip.style.height = size + "px";
    rip.style.left = (e.clientX - r.left - size / 2) + "px";
    rip.style.top = (e.clientY - r.top - size / 2) + "px";
    btn.appendChild(rip);
    setTimeout(function () { rip.remove(); }, 600);
  });

  // 6. Custom obsidian glass confirm dialog for delete links
  function initConfirmModal() {
    var backdrop = document.createElement("div");
    backdrop.className = "cine-modal-backdrop";
    backdrop.innerHTML =
      '<div class="cine-modal" role="dialog" aria-modal="true">' +
      '  <h4 id="cmTitle">确认删除</h4>' +
      '  <p id="cmMsg">确定要永久删除这条记录吗？该操作会同步写入审计日志。</p>' +
      '  <div class="cine-modal-ops">' +
      '    <button type="button" class="btn gray sm" id="cmCancel">取消</button>' +
      '    <button type="button" class="btn red sm" id="cmOk">确认删除</button>' +
      '  </div>' +
      '</div>';
    document.body.appendChild(backdrop);

    var pendingHref = null;
    var okBtn = backdrop.querySelector("#cmOk");
    var cancelBtn = backdrop.querySelector("#cmCancel");

    function close() {
      backdrop.classList.remove("open");
      pendingHref = null;
    }

    cancelBtn.addEventListener("click", close);
    backdrop.addEventListener("click", function (e) {
      if (e.target === backdrop) close();
    });
    okBtn.addEventListener("click", function () {
      var href = pendingHref;
      close();
      if (href) window.location.href = href;
    });

    document.addEventListener("click", function (e) {
      var a = e.target.closest("a[data-confirm]");
      if (!a) return;
      e.preventDefault();
      pendingHref = a.getAttribute("href");
      backdrop.querySelector("#cmMsg").textContent = a.getAttribute("data-confirm");
      backdrop.classList.add("open");
    });
  }

  // 7. Brand crest 5-click secret trigger for Academic Tarot Theater
  function initBrandSecret() {
    var brand = document.getElementById("brandSecret");
    if (!brand) return;
    var clicks = 0;
    var last = 0;
    brand.addEventListener("click", function () {
      var now = Date.now();
      if (now - last > 1400) clicks = 0;
      clicks++;
      last = now;
      if (clicks === 3) {
        showToast("✦ 校徽星印正在苏醒…再轻点 2 次揭开命运牌阵", 1600);
      } else if (clicks >= 5) {
        clicks = 0;
        if (window.openTarotTheater) window.openTarotTheater({ mode: "spread" });
      }
    });
  }

  document.addEventListener("DOMContentLoaded", function () {
    initTiltCards();
    initCountUp();
    initConfirmModal();
    initBrandSecret();
  });
})();
