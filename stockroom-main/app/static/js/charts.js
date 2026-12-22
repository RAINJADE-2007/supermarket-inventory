/* Stockroom - "The warehouse floor": Chart.js palette and defaults.
   Public API: window.StockCharts (flowChart, categoryChart, moversChart, levelChart, setData, colors).
   The dashboard and product pages use flowChart, categoryChart and levelChart; moversChart is unused.
   Carbon and signal-yellow marks, Archivo labels, Chivo Mono ticks, square swatches, no radii.
   Time-axis labels thin out on narrow canvases so neighbouring dates never run into each other.
   Charts redraw once Archivo and Chivo Mono have loaded, because canvas text does not wait for webfonts. */
(function () {
  "use strict";

  if (!window.Chart) return;

  const colors = {
    received: "#191b1d",
    issued: "#ffc800",
    edge: "#191b1d",
    value: "#191b1d",
    level: "#191b1d",
    levelFill: "rgba(25, 27, 29, 0.07)",
    reorder: "#b3121b",
    grid: "#e1e5e6",
    axis: "#191b1d",
    text: "#50585c",
    ink: "#191b1d",
  };
  const fonts = {
    ui: '"Archivo", "Arial Narrow", Arial, sans-serif',
    mono: '"Chivo Mono", ui-monospace, Consolas, monospace',
  };
  const reduce = window.matchMedia("(prefers-reduced-motion: reduce)").matches;

  Chart.defaults.font.family = fonts.ui;
  Chart.defaults.font.size = 12;
  Chart.defaults.color = colors.text;
  Chart.defaults.animation.duration = reduce ? 0 : 300;
  Chart.defaults.maintainAspectRatio = false;
  Object.assign(Chart.defaults.plugins.legend.labels, {
    usePointStyle: true,
    pointStyle: "rect",
    boxWidth: 10,
    boxHeight: 10,
    padding: 14,
    color: colors.ink,
    font: { weight: "700", size: 12 },
  });
  Object.assign(Chart.defaults.plugins.tooltip, {
    backgroundColor: colors.ink,
    titleColor: "#ffc800",
    bodyColor: "#ffffff",
    padding: 10,
    cornerRadius: 0,
    boxPadding: 4,
    usePointStyle: true,
    titleFont: { family: fonts.ui, weight: "700" },
    bodyFont: { family: fonts.mono, size: 12 },
  });

  const units = new Intl.NumberFormat("en-IN");
  const rupees = new Intl.NumberFormat("en-IN", { style: "currency", currency: "INR", maximumFractionDigits: 0 });

  function compactRupees(value) {
    if (value >= 1e7) return `₹${(value / 1e7).toFixed(1)} Cr`;
    if (value >= 1e5) return `₹${(value / 1e5).toFixed(1)} L`;
    if (value >= 1e3) return `₹${Math.round(value / 1e3)}K`;
    return `₹${value}`;
  }

  function truncate(text, max) {
    return text.length > max ? `${text.slice(0, max - 1).trimEnd()}…` : text;
  }

  const mono = { family: fonts.mono, size: 11 };

  const valueAxis = {
    beginAtZero: true,
    grid: { color: colors.grid },
    border: { display: false },
    ticks: { precision: 0, padding: 6, font: mono },
  };

  const categoryAxis = {
    grid: { display: false },
    border: { color: colors.axis, width: 2 },
  };

  const bar = { borderRadius: 0, borderSkipped: "start", maxBarThickness: 26 };

  // Day labels ("10 Aug") are ~42px of Chivo Mono plus 12px autoSkipPadding.
  // Below 420px of canvas (phones) show 4, below 600px 6, otherwise the chart's own maximum.
  function tickLimit(width, max) {
    if (width < 420) return 4;
    if (width < 600) return 6;
    return max;
  }

  function timeAxis(canvas, max) {
    const width = canvas.parentElement ? canvas.parentElement.clientWidth : 800;
    return {
      ...categoryAxis,
      ticks: { maxRotation: 0, autoSkip: true, autoSkipPadding: 12, maxTicksLimit: tickLimit(width, max), font: mono },
    };
  }

  // onResize runs before Chart.js re-lays out, so the new limit applies to the same redraw.
  function fitTicks(max) {
    return (chart, size) => {
      chart.options.scales.x.ticks.maxTicksLimit = tickLimit(size.width, max);
    };
  }

  // Value labels on the horizontal bars ("₹3.0 L") are ~45px of Chivo Mono: they stay level
  // (never rotate) and a canvas under 300px (the col-xl-4 panel from 1200 to ~1340px, small
  // phones) asks for 3, else 5 (₹0 to ₹3.0 L in four steps at 1366, as in the mock).
  function valueTickLimit(width) {
    return width < 300 ? 3 : 5;
  }

  function fitValueTicks(chart, size) {
    chart.options.scales.x.ticks.maxTicksLimit = valueTickLimit(size.width);
  }

  function flowChart(canvas, flow) {
    return new Chart(canvas, {
      type: "bar",
      data: {
        labels: flow.labels,
        datasets: [
          { label: "Received", data: flow.in, backgroundColor: colors.received, ...bar, maxBarThickness: 12 },
          {
            label: "Issued",
            data: flow.out,
            backgroundColor: colors.issued,
            borderColor: colors.edge,
            borderWidth: 1,
            ...bar,
            maxBarThickness: 12,
          },
        ],
      },
      options: {
        onResize: fitTicks(10),
        interaction: { mode: "index", intersect: false },
        datasets: { bar: { categoryPercentage: 0.84, barPercentage: 0.94 } }, // 30 days: bars as wide as the day allows, up to 12px
        plugins: {
          legend: { position: "top", align: "end" },
          tooltip: {
            callbacks: { label: (ctx) => ` ${ctx.dataset.label}: ${units.format(ctx.parsed.y)} units` },
          },
        },
        scales: {
          x: timeAxis(canvas, 10),
          y: valueAxis,
        },
      },
    });
  }

  function horizontalBars(canvas, labels, values, color, options) {
    const width = canvas.parentElement ? canvas.parentElement.clientWidth : 800;
    return new Chart(canvas, {
      type: "bar",
      data: { labels, datasets: [{ data: values, backgroundColor: color, ...bar }] },
      options: {
        onResize: fitValueTicks,
        indexAxis: "y",
        plugins: {
          legend: { display: false },
          tooltip: { callbacks: options.tooltip },
        },
        scales: {
          x: {
            ...valueAxis,
            ticks: {
              ...valueAxis.ticks,
              maxRotation: 0,
              autoSkipPadding: 12,
              maxTicksLimit: valueTickLimit(width),
              callback: options.tick,
            },
          },
          y: { ...categoryAxis, ticks: { autoSkip: false, color: colors.ink, callback: options.label } },
        },
      },
    });
  }

  function categoryChart(canvas, data) {
    return horizontalBars(canvas, data.labels, data.values, colors.value, {
      tick: (value) => compactRupees(value),
      label(index) { return truncate(this.getLabelForValue(index), 18); },
      tooltip: { label: (ctx) => ` ${rupees.format(ctx.parsed.x)} at cost` },
    });
  }

  // Not used by the dashboard, which shows the fastest movers as a ranked list (#movers-list).
  function moversChart(canvas, data) {
    return horizontalBars(canvas, data.labels, data.values, colors.issued, {
      tick: (value) => units.format(value),
      label(index) { return truncate(this.getLabelForValue(index), 22); },
      tooltip: {
        title: (items) => items[0].label,
        label: (ctx) => ` ${units.format(ctx.parsed.x)} units issued`,
      },
    });
  }

  function levelChart(canvas, data) {
    const reorder = data.labels.map(() => data.reorder_level);
    return new Chart(canvas, {
      type: "line",
      data: {
        labels: data.labels,
        datasets: [
          {
            label: "On hand",
            data: data.values,
            stepped: "after",
            borderColor: colors.level,
            backgroundColor: colors.levelFill,
            borderWidth: 2,
            fill: "origin",
            pointRadius: 0,
            pointHoverRadius: 6,
            pointStyle: "rect",
            pointHoverBackgroundColor: "#ffc800",
            pointHoverBorderColor: colors.ink,
            pointHoverBorderWidth: 2,
          },
          {
            label: "Reorder level",
            data: reorder,
            borderColor: colors.reorder,
            borderWidth: 2,
            borderDash: [6, 4],
            pointRadius: 0,
            pointHoverRadius: 0,
            fill: false,
          },
        ],
      },
      options: {
        onResize: fitTicks(8),
        interaction: { mode: "index", intersect: false },
        plugins: {
          // line swatches: a rect swatch of the 7 % fill reads as an empty checkbox
          legend: { position: "top", align: "end", labels: { pointStyle: "line", boxWidth: 22 } },
          tooltip: {
            callbacks: { label: (ctx) => ` ${ctx.dataset.label}: ${units.format(ctx.parsed.y)} ${data.unit}` },
          },
        },
        scales: {
          x: timeAxis(canvas, 8),
          y: { ...valueAxis, suggestedMax: Math.max(...data.values, data.reorder_level) * 1.15 || 5 },
        },
      },
    });
  }

  function setData(chart, labels, series) {
    chart.data.labels = labels;
    series.forEach((values, i) => {
      chart.data.datasets[i].data = values;
    });
    chart.update();
  }

  // Canvas text is drawn with whatever font is ready at that moment, and Chart.js caches label
  // widths per font string. When the webfonts arrive, drop those cached widths (they were measured
  // in the fallback font) and redraw every chart without animation. `_longestTextCache` is internal,
  // but Chart.js is pinned to 4.4.4 by SRI in base.html, so it can't change underneath us.
  const fontsLoaded = Promise.all(
    ['400 12px "Archivo"', '700 12px "Archivo"', '400 11px "Chivo Mono"'].map((font) => document.fonts.load(font))
  );
  fontsLoaded
    .then(() => {
      Object.values(Chart.instances).forEach((chart) => {
        Object.values(chart.scales).forEach((scale) => {
          scale._longestTextCache = {};
        });
        chart.update("none");
      });
    })
    .catch(() => {});

  window.StockCharts = { flowChart, categoryChart, moversChart, levelChart, setData, colors };
})();
