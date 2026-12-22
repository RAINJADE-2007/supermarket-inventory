(function () {
  "use strict";

  const csrfToken = document.querySelector('meta[name="csrf-token"]')?.content || "";
  const REFRESH_MS = 10000;

  const format = {
    inr: new Intl.NumberFormat("en-IN", { style: "currency", currency: "INR", maximumFractionDigits: 0 }),
    inr2: new Intl.NumberFormat("en-IN", { style: "currency", currency: "INR", minimumFractionDigits: 2 }),
    num: new Intl.NumberFormat("en-IN"),
  };

  function el(tag, className, text) {
    const node = document.createElement(tag);
    if (className) node.className = className;
    if (text !== undefined) node.textContent = text;
    return node;
  }

  async function handle(response) {
    if (response.status === 401) {
      // Session expired; a reload sends the user to the login page.
      window.location.reload();
      throw new Error("Signed out");
    }
    const data = await response.json().catch(() => ({}));
    if (!response.ok) throw new Error(data.error || `Request failed (${response.status})`);
    return data;
  }

  function getJSON(url) {
    return fetch(url, {
      headers: { Accept: "application/json" },
      credentials: "same-origin",
      cache: "no-store",
    }).then(handle);
  }

  // Flask-WTF checks this header on every POST, so AJAX requests get the
  // same CSRF protection as normal form submissions.
  function postJSON(url, body) {
    return fetch(url, {
      method: "POST",
      headers: { "Content-Type": "application/json", Accept: "application/json", "X-CSRFToken": csrfToken },
      credentials: "same-origin",
      body: JSON.stringify(body),
    }).then(handle);
  }

  const toastIcons = {
    success: "bi-check-circle-fill",
    danger: "bi-x-octagon-fill",
    warning: "bi-exclamation-triangle-fill",
    info: "bi-info-circle-fill",
  };

  function showToast(message, category = "info") {
    const stack = document.getElementById("toast-stack");
    if (!stack) return;
    const toast = el("div", `toast app-toast toast-${category}`);
    toast.setAttribute("role", category === "danger" || category === "warning" ? "alert" : "status");
    const body = el("div", "toast-body");
    const close = el("button", "btn-close btn-close-sm");
    close.type = "button";
    close.dataset.bsDismiss = "toast";
    close.setAttribute("aria-label", "Dismiss");
    body.append(el("i", `bi ${toastIcons[category] || toastIcons.info}`), el("span", "", message), close);
    toast.append(body);
    stack.append(toast);
    toast.addEventListener("hidden.bs.toast", () => toast.remove());
    bootstrap.Toast.getOrCreateInstance(toast, {
      delay: category === "danger" || category === "warning" ? 9000 : 5000,
    }).show();
  }

  const statusMeta = {
    in: ["bi-check-circle-fill", "In stock"],
    low: ["bi-exclamation-circle-fill", "Low stock"],
    out: ["bi-x-circle-fill", "Out of stock"],
  };

  function statusPill(status) {
    const [icon, label] = statusMeta[status] || statusMeta.in;
    const pill = el("span", `status-pill status-${status}`);
    pill.append(el("i", `bi ${icon}`), document.createTextNode(label));
    return pill;
  }

  function applyMeters(root = document) {
    root.querySelectorAll("[data-width]").forEach((bar) => {
      const width = Math.max(0, Math.min(100, parseFloat(bar.dataset.width) || 0));
      bar.style.width = `${width}%`;
    });
  }

  function renderAlerts(alerts) {
    const count = alerts.count;
    for (const id of ["bell-count", "nav-alert-count"]) {
      const badge = document.getElementById(id);
      if (!badge) continue;
      badge.textContent = count;
      badge.classList.toggle("d-none", count === 0);
    }

    const summary = document.getElementById("alert-menu-summary");
    if (summary) summary.textContent = `${count} item${count === 1 ? "" : "s"} at or below reorder level`;

    const list = document.getElementById("alert-menu-list");
    if (!list) return;
    list.replaceChildren();
    if (!alerts.items.length) {
      const empty = el("div", "alert-menu-empty");
      empty.append(el("i", "bi bi-check2-circle"), document.createTextNode(" Everything is above its reorder level."));
      list.append(empty);
      return;
    }
    for (const item of alerts.items) {
      const link = el("a", "alert-menu-item");
      link.href = item.url;
      const name = el("span", "alert-menu-name", item.name);
      name.append(el("small", "", item.sku));
      link.append(el("span", `status-dot status-${item.status}`), name,
        el("span", "alert-menu-qty", `${item.quantity} / ${item.reorder_level}`));
      list.append(link);
    }
  }

  function refreshAlerts() {
    const url = document.body.dataset.alertsUrl;
    if (!url) return Promise.resolve();
    return getJSON(url).then(renderAlerts).catch(() => {});
  }

  window.Stockroom = { format, el, getJSON, postJSON, showToast, statusPill, applyMeters, renderAlerts, refreshAlerts };

  // The dashboard refreshes alerts along with everything else, so only
  // other pages need their own poll for the bell badge.
  if (document.body.dataset.alertsUrl && document.body.dataset.page !== "dashboard") {
    setInterval(() => {
      if (!document.hidden) refreshAlerts();
    }, REFRESH_MS);
    document.addEventListener("visibilitychange", () => {
      if (!document.hidden) refreshAlerts();
    });
  }

  document.querySelectorAll("#toast-stack .toast").forEach((toast) => {
    toast.addEventListener("hidden.bs.toast", () => toast.remove());
    bootstrap.Toast.getOrCreateInstance(toast).show();
  });

  applyMeters();

  // Short screens: the sidebar nav scrolls on its own, so bring the active plate into view
  // (scrolls the nav only, never the page).
  const sidebarNav = document.querySelector(".sidebar-nav");
  const activePlate = sidebarNav?.querySelector(".nav-item.active");
  if (activePlate && sidebarNav.scrollHeight > sidebarNav.clientHeight) {
    const navBox = sidebarNav.getBoundingClientRect();
    const plateBox = activePlate.getBoundingClientRect();
    if (plateBox.bottom > navBox.bottom || plateBox.top < navBox.top) {
      sidebarNav.scrollTop += plateBox.top - navBox.top - (navBox.height - plateBox.height) / 2;
    }
  }

  // Narrow top bars (phones, small tablets): when the full placeholder would be clipped, show the
  // short one instead. The aria-label is unchanged.
  const topSearch = document.querySelector(".topbar-search input[data-placeholder-short]");
  if (topSearch) {
    const fullPlaceholder = topSearch.placeholder;
    const measure = document.createElement("canvas").getContext("2d");
    const fitPlaceholder = () => {
      const style = getComputedStyle(topSearch);
      measure.font = `${style.fontWeight} ${style.fontSize} ${style.fontFamily}`;
      const room = topSearch.clientWidth - parseFloat(style.paddingLeft) - parseFloat(style.paddingRight);
      topSearch.placeholder = measure.measureText(fullPlaceholder).width <= room
        ? fullPlaceholder
        : topSearch.dataset.placeholderShort;
    };
    fitPlaceholder();
    document.fonts?.ready.then(fitPlaceholder);
    if (window.ResizeObserver) new ResizeObserver(fitPlaceholder).observe(topSearch);
  }

  const confirmModal = document.getElementById("confirm-modal");
  let pendingForm = null;
  if (confirmModal) {
    const modal = bootstrap.Modal.getOrCreateInstance(confirmModal);
    document.addEventListener("submit", (event) => {
      const form = event.target;
      if (!form.matches("form[data-confirm]")) return;
      event.preventDefault();
      pendingForm = form;
      document.getElementById("confirm-message").textContent = form.dataset.confirm;
      document.getElementById("confirm-ok").textContent = form.dataset.confirmLabel || "Confirm";
      modal.show();
    });
    document.getElementById("confirm-ok").addEventListener("click", () => {
      modal.hide();
      // form.submit() skips the submit event, so the dialog doesn't reopen.
      if (pendingForm) pendingForm.submit();
    });
  }

  document.addEventListener("click", (event) => {
    const row = event.target.closest("tr[data-href]");
    if (row && !event.target.closest("a, button, input, select, label")) {
      window.location.href = row.dataset.href;
    }

    const toggle = event.target.closest("[data-toggle-password]");
    if (toggle) {
      const input = toggle.parentElement.querySelector("input");
      const show = input.type === "password";
      input.type = show ? "text" : "password";
      toggle.setAttribute("aria-label", show ? "Hide password" : "Show password");
      toggle.querySelector(".bi").className = show ? "bi bi-eye-slash" : "bi bi-eye";
    }

    if (event.target.closest("[data-print]")) window.print();
  });

  const resetModal = document.getElementById("reset-modal");
  if (resetModal) {
    resetModal.addEventListener("show.bs.modal", (event) => {
      const button = event.relatedTarget;
      const form = document.getElementById("reset-form");
      form.action = button.dataset.resetUrl;
      form.reset();
      resetModal.querySelector("[data-reset-username]").textContent = button.dataset.username;
    });
    resetModal.addEventListener("shown.bs.modal", () => resetModal.querySelector("input[type=password]").focus());
  }
})();
