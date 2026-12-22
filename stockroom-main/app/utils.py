import csv
import io
from datetime import UTC, date, datetime, time, timedelta, timezone
from urllib.parse import urlsplit

from flask import Response, request

# IST has no daylight saving, so a fixed offset is enough and avoids
# depending on the tzdata package on Windows.
IST = timezone(timedelta(hours=5, minutes=30), "IST")


def to_ist(value):
    if value is None:
        return None
    if value.tzinfo is None:
        value = value.replace(tzinfo=UTC)
    return value.astimezone(IST)


def ist_midnight_utc(day):
    """Start of an IST calendar day, as the naive UTC datetime we store."""
    start = datetime.combine(day, time.min, tzinfo=IST)
    return start.astimezone(UTC).replace(tzinfo=None)


def ist_today():
    return datetime.now(IST).date()


def parse_date(value):
    try:
        return date.fromisoformat(value) if value else None
    except ValueError:
        return None


def is_safe_redirect(target):
    """Only allow same-site relative paths, to avoid open redirects via ?next=."""
    if not target:
        return False
    # Browsers treat backslashes like forward slashes, so "/\evil.com"
    # would otherwise slip through as a protocol-relative URL.
    target = target.replace("\\", "/")
    parts = urlsplit(target)
    return (
        not parts.scheme
        and not parts.netloc
        and target.startswith("/")
        and not target.startswith("//")
    )


def diff_dicts(before, after):
    return {k: [before.get(k), v] for k, v in after.items() if before.get(k) != v}


def client_ip():
    # remote_addr only; X-Forwarded-For is client-controlled unless the app
    # sits behind a proxy configured with ProxyFix.
    return request.remote_addr or ""


def _safe_cell(value):
    # Spreadsheet apps execute cells that start with these characters as
    # formulas, so prefix them to keep exported text inert.
    if isinstance(value, str) and value[:1] in ("=", "+", "-", "@", "\t", "\r"):
        return "'" + value
    return value


def csv_response(filename, header, rows):
    buffer = io.StringIO()
    # The BOM makes Excel open the file as UTF-8 so the rupee sign and
    # non-ASCII names come through intact.
    buffer.write("﻿")
    writer = csv.writer(buffer)
    writer.writerow(header)
    for row in rows:
        writer.writerow([_safe_cell(value) for value in row])
    response = Response(buffer.getvalue(), mimetype="text/csv")
    response.headers["Content-Disposition"] = f'attachment; filename="{filename}"'
    return response
