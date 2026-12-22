from flask_login import current_user

from .extensions import db
from .models import AuditLog
from .utils import client_ip


def record_audit(action, target="", details=None, user=None, username=None):
    """Add an audit entry to the current session. The caller commits."""
    if user is None and current_user and current_user.is_authenticated:
        user = current_user
    entry = AuditLog(
        action=action,
        target=target,
        details=details or None,
        user_id=user.id if user else None,
        username=username or (user.username if user else ""),
        ip_address=client_ip(),
    )
    db.session.add(entry)
    return entry
