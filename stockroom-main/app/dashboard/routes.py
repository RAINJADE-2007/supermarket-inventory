from flask import render_template
from flask_login import login_required

from . import bp
from .stats import dashboard_payload


@bp.route("/")
@login_required
def index():
    return render_template("dashboard/index.html", data=dashboard_payload())
