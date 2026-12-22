from flask import Blueprint

bp = Blueprint("stock", __name__)

from . import routes  # noqa: E402,F401
