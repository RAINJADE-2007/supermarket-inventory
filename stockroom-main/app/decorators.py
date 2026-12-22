from functools import wraps

from flask import abort
from flask_login import current_user, login_required


def role_required(role):
    """Allow the view for `role` and every role ranked above it.

    Roles are ordered staff < manager < admin, so @role_required("manager")
    admits managers and admins. Unauthenticated users go to the login page;
    authenticated users without the role get a 403.
    """

    def decorator(view):
        @wraps(view)
        @login_required
        def wrapped(*args, **kwargs):
            if not current_user.has_role(role):
                abort(403)
            return view(*args, **kwargs)

        return wrapped

    return decorator
