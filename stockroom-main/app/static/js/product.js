(function () {
  "use strict";

  const { el, format, postJSON, showToast, statusPill, refreshAlerts } = window.Stockroom;

  const levelData = document.getElementById("level-data");
  const chart = levelData && window.StockCharts
    ? StockCharts.levelChart(document.getElementById("level-chart"), JSON.parse(levelData.textContent))
    : null;

  const form = document.getElementById("quick-move-form");
  if (!form) return;

  const modalEl = document.getElementById("quick-move");
  const kind = form.elements.kind;
  const quantity = form.elements.quantity;
  const errorBox = document.getElementById("qm-error");
  const submit = document.getElementById("qm-submit");
  const kindIcons = {
    in: "bi-box-arrow-in-down",
    out: "bi-box-arrow-up",
    return: "bi-arrow-counterclockwise",
    adjust: "bi-sliders",
  };
  const timeFormat = new Intl.DateTimeFormat("en-IN", {
    day: "2-digit",
    month: "short",
    hour: "2-digit",
    minute: "2-digit",
    hour12: true,
    timeZone: "Asia/Kolkata",
  });

  // Matches the server's "07 Oct, 04:34 PM" so new rows look like the rest.
  function formatTime(iso) {
    const parts = Object.fromEntries(
      timeFormat.formatToParts(new Date(iso)).map((part) => [part.type, part.value])
    );
    return `${parts.day} ${parts.month}, ${parts.hour}:${parts.minute} ${parts.dayPeriod.toUpperCase()}`;
  }

  function syncKind() {
    const value = kind.value;
    form.querySelectorAll("[data-kinds]").forEach((field) => {
      field.classList.toggle("d-none", !field.dataset.kinds.split(" ").includes(value));
    });
    if (value === "adjust") {
      quantity.removeAttribute("min");
      quantity.placeholder = "e.g. -2";
    } else {
      quantity.min = "1";
      quantity.placeholder = "";
    }
  }

  function showError(message) {
    errorBox.textContent = message;
    errorBox.classList.toggle("d-none", !message);
  }

  modalEl.addEventListener("show.bs.modal", (event) => {
    form.reset();
    showError("");
    const requested = event.relatedTarget && event.relatedTarget.dataset.kind;
    if (requested) kind.value = requested;
    syncKind();
  });
  modalEl.addEventListener("shown.bs.modal", () => quantity.focus());
  kind.addEventListener("change", syncKind);

  function addHistoryRow(movement, note, reference) {
    const body = document.getElementById("history-body");
    if (!body) return false;
    const row = el("tr", "history-new");

    const when = el("td", "when", formatTime(movement.at));
    const type = el("td");
    const pill = el("span", `kind-pill kind-${movement.kind}`);
    pill.append(el("i", `bi ${kindIcons[movement.kind]}`), document.createTextNode(movement.kind_label));
    type.append(pill);

    const change = el("td", "text-end");
    change.append(el("span", `qty-change ${movement.change > 0 ? "up" : "down"}`,
      movement.change > 0 ? `+${movement.change}` : `${movement.change}`));

    const levels = el("td", "text-end num text-muted", `${movement.qty_after - movement.change} → `);
    levels.append(el("span", "text-body fw-semibold", movement.qty_after));

    const details = el("td", "d-none d-md-table-cell cell-details");
    if (reference) details.append(el("span", "ref", reference));
    if (note) details.append(el("span", "note", note));

    const by = el("td", "", movement.user);

    // Same explicit table roles as the server-rendered rows (the table restacks on phones).
    row.setAttribute("role", "row");
    const cells = [when, type, change, levels, by, details];
    cells.forEach((cell) => cell.setAttribute("role", "cell"));
    row.append(...cells);
    body.prepend(row);
    return true;
  }

  form.addEventListener("submit", (event) => {
    event.preventDefault();
    const qty = parseInt(quantity.value, 10);
    if (Number.isNaN(qty)) {
      showError("Enter a quantity.");
      return;
    }
    const payload = {
      kind: kind.value,
      quantity: qty,
      reference: form.elements.reference.value.trim(),
      reason: form.elements.reason.value,
      note: form.elements.note.value.trim(),
    };

    submit.disabled = true;
    postJSON(form.dataset.url, payload)
      .then((data) => {
        bootstrap.Modal.getInstance(modalEl).hide();
        const product = data.product;
        document.getElementById("onhand-qty").textContent = format.num.format(product.quantity);
        document.getElementById("qm-onhand").textContent = product.quantity;
        document.getElementById("product-status").replaceChildren(statusPill(product.status));
        // The shelf tag's top band switches between plain, hazard tape (low) and keep-clear tape (out)
        document.querySelector(".shelf-tag")?.setAttribute("data-status", product.status);
        const value = document.getElementById("stock-value");
        value.textContent = format.inr2.format(product.quantity * Number(value.dataset.cost));

        if (!addHistoryRow(data.movement, payload.note, payload.kind === "in" ? payload.reference : "")) {
          window.location.reload();
          return;
        }
        if (chart) {
          const values = chart.data.datasets[0].data;
          values[values.length - 1] = product.quantity;
          chart.update();
        }

        showToast(`${data.movement.kind_label} saved. ${product.quantity} on hand now.`, "success");
        if (data.warning) showToast(data.warning, "warning");
        refreshAlerts();
      })
      .catch((error) => showError(error.message))
      .finally(() => {
        submit.disabled = false;
      });
  });
})();
