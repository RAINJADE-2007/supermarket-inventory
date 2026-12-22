from datetime import UTC, datetime
from decimal import ROUND_HALF_UP, Decimal

from flask import request, url_for

from .utils import to_ist


def format_inr(value, decimals=2, symbol=True):
    """Format a number with Indian digit grouping, e.g. 123456.5 -> ₹1,23,456.50."""
    if value is None:
        return "-"
    quant = Decimal(1).scaleb(-decimals)
    amount = Decimal(str(value)).quantize(quant, rounding=ROUND_HALF_UP)
    sign = "-" if amount < 0 else ""
    text = f"{abs(amount):.{decimals}f}"
    whole, _, fraction = text.partition(".")

    if len(whole) > 3:
        head, tail = whole[:-3], whole[-3:]
        groups = []
        while len(head) > 2:
            groups.insert(0, head[-2:])
            head = head[:-2]
        if head:
            groups.insert(0, head)
        whole = ",".join(groups + [tail])

    result = f"{whole}.{fraction}" if fraction else whole
    return f"{sign}{'₹' if symbol else ''}{result}"


def format_number(value):
    """Indian grouping without the currency sign or paise."""
    return format_inr(value, decimals=0, symbol=False)


def format_datetime(value, fmt="%d %b %Y, %I:%M %p"):
    if value is None:
        return "-"
    return to_ist(value).strftime(fmt)


def format_date(value, fmt="%d %b %Y"):
    return format_datetime(value, fmt)


def time_ago(value):
    if value is None:
        return "never"
    now = datetime.now(UTC).replace(tzinfo=None)
    seconds = int((now - value).total_seconds())
    if seconds < 60:
        return "just now"
    minutes = seconds // 60
    if minutes < 60:
        return f"{minutes} min ago"
    hours = minutes // 60
    if hours < 24:
        return f"{hours} hr ago"
    days = hours // 24
    if days == 1:
        return "yesterday"
    if days < 30:
        return f"{days} days ago"
    return format_date(value)


def signed(value):
    return f"{value:+d}" if value else "0"


def code128(text):
    """Glyph string for the "Libre Barcode 128" font: Code 128 set B with start, checksum and stop.

    'A-01' -> 'ÌA-01iÎ'. Returns '' for anything set B can't encode, so a bad value never breaks a page.
    """
    values = []
    for ch in str(text or ""):
        value = ord(ch) - 32
        if not 0 <= value <= 95:
            return ""
        values.append(value)
    if not values:
        return ""
    check = (104 + sum(v * i for i, v in enumerate(values, 1))) % 103

    def glyph(v):
        return "Â" if v == 0 else chr(v + 32) if v < 95 else chr(v + 100)

    return "Ì" + "".join(glyph(v) for v in values) + glyph(check) + "Î"


def url_with(**changes):
    """The current URL with some query parameters replaced (for sorting/paging)."""
    args = request.args.to_dict()
    args.update(changes)
    args = {key: value for key, value in args.items() if value not in (None, "")}
    return url_for(request.endpoint, **(request.view_args or {}), **args)


def register_filters(app):
    app.add_template_filter(format_inr, "inr")
    app.add_template_filter(format_number, "num")
    app.add_template_filter(format_datetime, "dt")
    app.add_template_filter(format_date, "date")
    app.add_template_filter(time_ago, "ago")
    app.add_template_filter(signed, "signed")
    app.add_template_filter(code128, "code128")
    app.add_template_global(url_with)
