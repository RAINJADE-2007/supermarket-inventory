(function () {
  "use strict";

  const form = document.getElementById("movement-form");
  if (!form) return;

  const select = form.querySelector("[data-product-select]");
  const quantity = form.elements.quantity;
  const supplier = form.elements.supplier_id;
  const label = document.getElementById("quantity-label");
  const help = document.getElementById("quantity-help");
  const peek = document.getElementById("product-peek");

  function currentKind() {
    const checked = form.querySelector('input[name="kind"]:checked');
    return checked ? checked.value : "out";
  }

  function updatePeek(kind) {
    const option = select.selectedOptions[0];
    if (!option || option.value === "0") {
      peek.classList.add("d-none");
      quantity.removeAttribute("max");
      return;
    }
    const { qty, unit, reorder, location } = option.dataset;
    document.getElementById("peek-qty").textContent = `${qty} ${unit}`;
    document.getElementById("peek-reorder").textContent = `${reorder} ${unit}`;
    document.getElementById("peek-location").textContent = location || "No location set";
    peek.classList.toggle("is-low", Number(qty) <= Number(reorder));
    peek.classList.remove("d-none");

    if (kind === "out") quantity.max = qty;
    else quantity.removeAttribute("max");

    // Default the supplier to the product's preferred one for stock-ins.
    if (kind === "in" && supplier && supplier.value === "0" && option.dataset.supplier !== "0") {
      supplier.value = option.dataset.supplier;
    }
  }

  function sync() {
    const kind = currentKind();
    form.querySelectorAll("[data-kinds]").forEach((field) => {
      field.classList.toggle("d-none", !field.dataset.kinds.split(" ").includes(kind));
    });

    if (kind === "adjust") {
      label.textContent = "Change in quantity";
      help.textContent = "Negative to remove units (e.g. -2), positive to add.";
      quantity.removeAttribute("min");
    } else {
      label.textContent = "Quantity";
      help.textContent = kind === "out" ? "Whole units, up to what's on hand." : "Whole units, at least 1.";
      quantity.min = "1";
    }
    updatePeek(kind);
  }

  form.addEventListener("change", (event) => {
    if (event.target.name === "kind" || event.target === select) sync();
  });
  sync();
})();
