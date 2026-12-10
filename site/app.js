// PageMind site: motion, tabs, browser check. The installer itself arrives in Phase 2.
(() => {
  const reduce = matchMedia("(prefers-reduced-motion: reduce)").matches;
  const $ = (s, el = document) => el.querySelector(s);
  const $$ = (s, el = document) => [...el.querySelectorAll(s)];

  // Sticky nav shadow
  const nav = $(".nav");
  const onScroll = () => nav.classList.toggle("is-stuck", scrollY > 8);
  addEventListener("scroll", onScroll, { passive: true });
  onScroll();

  // Reveal on scroll, with a small stagger for siblings
  const io = new IntersectionObserver((entries) => {
    for (const e of entries) {
      if (!e.isIntersecting) continue;
      const sibs = $$(".reveal", e.target.parentElement);
      const i = Math.max(0, sibs.indexOf(e.target));
      e.target.style.transitionDelay = `${Math.min(i, 5) * 70}ms`;
      e.target.classList.add("is-in");
      io.unobserve(e.target);
    }
  }, { rootMargin: "0px 0px -8% 0px", threshold: 0.12 });
  $$(".reveal").forEach((el) => io.observe(el));

  // Swap a device screen with an e-ink style full refresh
  function swapScreen(device, src, alt) {
    const img = $(".device__screen img", device);
    if (!img || img.getAttribute("src") === src) return;
    if (reduce) { img.src = src; if (alt) img.alt = alt; return; }
    const next = new Image();
    next.src = src;
    const go = () => {
      device.classList.remove("is-refreshing");
      void device.offsetWidth; // restart the animation
      device.classList.add("is-refreshing");
      setTimeout(() => { img.src = src; if (alt) img.alt = alt; }, 230);
      setTimeout(() => device.classList.remove("is-refreshing"), 520);
    };
    next.complete ? go() : (next.onload = go);
  }

  // Hero demo loop
  const hero = $('[data-cycle="hero"]');
  const rail = $$(".steps-rail li");
  const seq = [
    ["01-reading.png", 0, 2600, "A book page on the e-reader"],
    ["02-select.png", 1, 2200, "A passage selected, with the Ask AI button"],
    ["03-picker.png", 2, 2000, "The Ask AI menu: Explain, Define, Translate, Ask a question"],
    ["04-explain.png", 3, 3600, "Ask AI explaining the passage in simple words"],
    ["06-other-language.png", 0, 2400, "A Hindi page from Premchand"],
    ["03-picker.png", 2, 1600, "The Ask AI menu"],
    ["07-translate-english.png", 3, 3600, "The page translated into English"],
    ["13-home-stats.png", 0, 3200, "Home with a reading streak"],
  ];
  if (hero) {
    let k = 0, timer;
    const step = () => {
      const [file, r, ms, alt] = seq[k];
      swapScreen(hero, `img/screens/${file}`, alt);
      rail.forEach((li, j) => li.classList.toggle("is-on", j === r));
      k = (k + 1) % seq.length;
      timer = setTimeout(step, ms);
    };
    seq.forEach(([f]) => { const i = new Image(); i.src = `img/screens/${f}`; });
    if (!reduce) timer = setTimeout(step, 1800);
    document.addEventListener("visibilitychange", () => {
      clearTimeout(timer);
      if (!document.hidden && !reduce) timer = setTimeout(step, 800);
    });
  }

  // Ask AI tabs drive the device on the right; they also auto-advance until touched
  const tabs = $$('[role="tab"]');
  const tabDevice = $("[data-tabs-target]");
  let tabTimer, touched = false;
  const select = (btn) => {
    tabs.forEach((t) => t.setAttribute("aria-selected", String(t === btn)));
    swapScreen(tabDevice, `img/screens/${btn.dataset.screen}`, btn.dataset.alt);
  };
  tabs.forEach((btn, i) => {
    btn.addEventListener("click", () => { touched = true; clearInterval(tabTimer); select(btn); });
    btn.addEventListener("keydown", (e) => {
      if (e.key !== "ArrowDown" && e.key !== "ArrowUp") return;
      e.preventDefault();
      const n = tabs[(i + (e.key === "ArrowDown" ? 1 : tabs.length - 1)) % tabs.length];
      n.focus(); n.click();
    });
  });
  if (tabDevice && !reduce) {
    const tio = new IntersectionObserver(([e]) => {
      clearInterval(tabTimer);
      if (e.isIntersecting && !touched) {
        tabTimer = setInterval(() => {
          const cur = tabs.findIndex((t) => t.getAttribute("aria-selected") === "true");
          select(tabs[(cur + 1) % tabs.length]);
        }, 3400);
      }
    }, { threshold: 0.4 });
    tio.observe(tabDevice);
  }

  // Toast
  const toast = $("#toast");
  let toastTimer;
  const say = (msg) => {
    toast.textContent = msg;
    toast.classList.add("is-on");
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => toast.classList.remove("is-on"), 4200);
  };

  // Installer (Phase 1: browser check only)
  const canFlash = "serial" in navigator;
  if (!canFlash) $("#browser-note").hidden = false;
  fetch("firmware/latest.json", { cache: "no-store" })
    .then((r) => (r.ok ? r.json() : null))
    .then((m) => { if (m && m.version) $("#fw-version").textContent = `PageMind ${m.version}`; })
    .catch(() => {});

  $("#install-btn").addEventListener("click", () => {
    if (!canFlash) { say("Open this page in Chrome or Edge on a computer to install."); return; }
    say("Preview build: the installer arrives in the next phase.");
  });
  $("#restore-btn").addEventListener("click", (e) => {
    e.preventDefault();
    say("Preview build: restore arrives with the installer.");
  });
})();
