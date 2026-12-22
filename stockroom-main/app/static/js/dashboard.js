(function () {
  "use strict";

  const root = document.getElementById("dashboard");
  if (!root || !window.StockCharts) return;

  const { el, format, getJSON, renderAlerts, applyMeters } = window.Stockroom;
  const REFRESH_MS = 10000;
  const kindIcons = {
    in: "bi-box-arrow-in-down",
    out: "bi-box-arrow-up",
    return: "bi-arrow-counterclockwise",
    adjust: "bi-sliders",
  };

  const initial = JSON.parse(document.getElementById("dashboard-data").textContent);
  // "Fastest moving" is a ranked pick list (#movers-list), not a chart.
  const charts = {
    flow: StockCharts.flowChart(document.getElementById("flow-chart"), initial.flow),
    category: StockCharts.categoryChart(document.getElementById("category-chart"), initial.value_by_category),
  };

  const statusPill = document.getElementById("live-status");
  const statusText = document.getElementById("live-text");
  let lastUpdated = Date.now();
  let failed = false;
  let timer = null;

  function setKpis(kpis) {
    root.querySelectorAll("[data-kpi]").forEach((node) => {
      const value = kpis[node.dataset.kpi];
      const text = node.dataset.format === "inr" ? format.inr.format(value) : format.num.format(value);
      if (node.textContent.trim() !== text) {
        node.textContent = text;
        // 11+ characters (a crore figure) needs a smaller fitted size in the value bin
        node.classList.toggle("is-long", text.length > 10);
        node.classList.add("changed");
        setTimeout(() => node.classList.remove("changed"), 1600);
      }
      // Low / out bins drop their tape when the count is zero
      const card = node.closest(".kpi-low, .kpi-out");
      if (card) card.classList.toggle("is-zero", Number(value) === 0);
    });
  }

  function renderMovers(movers) {
    const list = document.getElementById("movers-list");
    if (!list) return;
    list.replaceChildren();
    if (!movers.values.length) {
      list.append(el("li", "activity-empty", "Nothing issued in the last 30 days."));
      return;
    }
    const top = Math.max(...movers.values) || 1;
    movers.labels.forEach((label, i) => {
      const name = el("a", "mover-name", label);
      name.href = `${list.dataset.searchUrl}?q=${encodeURIComponent(movers.skus[i])}`;
      const qty = el("span", "mover-qty");
      qty.append(el("strong", "", format.num.format(movers.values[i])), document.createTextNode(" units"));
      const head = el("div", "mover-head");
      head.append(name, qty);

      const fill = el("span");
      fill.dataset.width = (movers.values[i] / top) * 100;
      const meter = el("div", "meter meter-move");
      meter.append(fill);
      const sub = el("div", "mover-sub");
      sub.append(el("span", "sku sku-sm", movers.skus[i]), meter);

      const body = el("div", "mover-body");
      body.append(head, sub);
      const item = el("li", "mover-item");
      item.append(el("span", "mover-rank", String(i + 1).padStart(2, "0")), body);
      list.append(item);
    });
    applyMeters(list);
  }

  function renderRecent(items) {
    const list = document.getElementById("recent-list");
    list.replaceChildren();
    if (!items.length) {
      list.append(el("li", "activity-empty", "No stock movements yet."));
      return;
    }
    for (const m of items) {
      const item = el("li", "activity-item");
      // The dock code (OUT, IN, RET, ADJ) is drawn by CSS; the kind is read once, from the hidden label.
      const icon = el("span", `activity-icon kind-${m.kind}`);
      icon.append(el("i", `bi ${kindIcons[m.kind] || "bi-dot"}`), el("span", "visually-hidden", m.kind_label));

      const body = el("div", "activity-body");
      const link = el("a", "activity-product", m.product);
      link.href = m.product_url;
      body.append(link, el("div", "activity-meta", `${m.user} · ${m.ago}`));

      const change = el("span", `qty-change ${m.change > 0 ? "up" : "down"}`, m.change > 0 ? `+${m.change}` : `${m.change}`);
      item.append(icon, body, change);
      list.append(item);
    }
  }

  function renderReorder(alerts) {
    document.getElementById("alert-total").textContent = alerts.count;
    const list = document.getElementById("reorder-list");
    list.replaceChildren();
    if (!alerts.items.length) {
      const empty = el("li", "activity-empty");
      empty.append(el("i", "bi bi-check2-circle"), document.createTextNode(" Everything is above its reorder level."));
      list.append(empty);
      return;
    }
    for (const a of alerts.items) {
      const item = el("li", "reorder-item");
      const head = el("div", "reorder-head");
      const name = el("a", "reorder-name", a.name);
      name.href = a.url;
      const qty = el("span", "reorder-qty");
      qty.append(el("strong", "", a.quantity), document.createTextNode(` / ${a.reorder_level} ${a.unit}`));
      head.append(name, qty);

      const meter = el("div", `meter meter-${a.status}`);
      const fill = el("span");
      fill.dataset.width = a.reorder_level ? Math.min(100, (a.quantity / a.reorder_level) * 100) : 0;
      meter.append(fill);
      item.append(head, meter);
      list.append(item);
    }
    applyMeters(list);
  }

  function describeAge() {
    const seconds = Math.max(0, Math.round((Date.now() - lastUpdated) / 1000));
    if (seconds < 5) return "just now";
    if (seconds < 60) return `${seconds}s ago`;
    return `${Math.floor(seconds / 60)} min ago`;
  }

  function updateStatus() {
    statusPill.classList.toggle("is-stale", failed);
    statusPill.classList.toggle("is-paused", document.hidden);
    statusText.textContent = failed
      ? `Connection lost · last update ${describeAge()}`
      : `Live · updated ${describeAge()}`;
  }

  function refresh() {
    return getJSON(root.dataset.url)
      .then((data) => {
        setKpis(data.kpis);
        StockCharts.setData(charts.flow, data.flow.labels, [data.flow.in, data.flow.out]);
        StockCharts.setData(charts.category, data.value_by_category.labels, [data.value_by_category.values]);
        renderMovers(data.top_movers);
        renderRecent(data.recent);
        renderReorder(data.alerts);
        renderAlerts(data.alerts);
        lastUpdated = Date.now();
        failed = false;
      })
      .catch(() => {
        failed = true;
      })
      .finally(updateStatus);
  }

  function schedule() {
    clearTimeout(timer);
    timer = setTimeout(() => {
      // No point polling a tab nobody is looking at; it catches up on return.
      if (document.hidden) return;
      refresh().then(schedule);
    }, REFRESH_MS);
  }

  document.addEventListener("visibilitychange", () => {
    updateStatus();
    if (!document.hidden) refresh().then(schedule);
  });

  setInterval(updateStatus, 1000);
  updateStatus();
  schedule();
})();
