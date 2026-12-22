import os

from flask import Flask, flash, jsonify, redirect, render_template, request, url_for
from flask_login import current_user
from flask_wtf.csrf import CSRFError

from .config import configs
from .extensions import csrf, db, login_manager, migrate
from .filters import register_filters
from .models import AdjustReason, MovementType, Role, User

APP_NAME = "Stockroom"

CDN = "https://cdn.jsdelivr.net"
CONTENT_SECURITY_POLICY = "; ".join(
    [
        "default-src 'self'",
        f"script-src 'self' {CDN}",
        f"style-src 'self' {CDN} https://fonts.googleapis.com",
        f"font-src 'self' {CDN} https://fonts.gstatic.com",
        "img-src 'self' data:",
        "connect-src 'self'",
        "object-src 'none'",
        "base-uri 'self'",
        "form-action 'self'",
        "frame-ancestors 'none'",
    ]
)


def create_app(config_name=None):
    config_name = config_name or os.environ.get("APP_CONFIG", "development")
    config = configs[config_name]

    app = Flask(__name__, instance_relative_config=True)
    app.config.from_object(config)
    config.init_app(app)
    os.makedirs(app.instance_path, exist_ok=True)

    db.init_app(app)
    migrate.init_app(app, db, render_as_batch=True)
    login_manager.init_app(app)
    csrf.init_app(app)

    register_filters(app)
    register_blueprints(app)
    register_error_handlers(app)
    register_request_hooks(app)

    from .cli import register_commands

    register_commands(app)
    return app


def register_blueprints(app):
    from .api import bp as api_bp
    from .auth import bp as auth_bp
    from .catalog import bp as catalog_bp
    from .dashboard import bp as dashboard_bp
    from .products import bp as products_bp
    from .reports import bp as reports_bp
    from .stock import bp as stock_bp
    from .users import bp as users_bp

    app.register_blueprint(auth_bp)
    app.register_blueprint(dashboard_bp)
    app.register_blueprint(products_bp, url_prefix="/products")
    app.register_blueprint(stock_bp, url_prefix="/stock")
    app.register_blueprint(catalog_bp, url_prefix="/catalog")
    app.register_blueprint(reports_bp, url_prefix="/reports")
    app.register_blueprint(users_bp, url_prefix="/admin")
    app.register_blueprint(api_bp, url_prefix="/api")


def _wants_json():
    return request.blueprint == "api" or request.path.startswith("/api/")


def register_error_handlers(app):
    def render_error(code, title, message):
        if _wants_json():
            return jsonify(error=message), code
        return (
            render_template("errors/error.html", code=code, title=title, message=message),
            code,
        )

    @app.errorhandler(403)
    def forbidden(error):
        return render_error(
            403,
            "Not allowed",
            "Your role doesn't have access to this page. " "Ask an admin if you think it should.",
        )

    @app.errorhandler(404)
    def not_found(error):
        return render_error(
            404, "Page not found", "That page doesn't exist or may have been moved."
        )

    @app.errorhandler(500)
    def server_error(error):
        db.session.rollback()
        return render_error(
            500,
            "Something went wrong",
            "The error has been logged. Try again, and if it keeps happening let an admin know.",
        )

    @app.errorhandler(CSRFError)
    def csrf_error(error):
        return render_error(
            400,
            "Form expired",
            "This form expired or didn't come from this site. "
            "Go back, reload the page and try again.",
        )


@login_manager.user_loader
def load_user(user_id):
    user = db.session.get(User, int(user_id))
    # Returning None for deactivated users ends their existing sessions too,
    # not just future logins.
    return user if user and user.is_active else None


@login_manager.unauthorized_handler
def unauthorized():
    if _wants_json():
        return jsonify(error="Authentication required."), 401
    flash(login_manager.login_message, "info")
    return redirect(url_for("auth.login", next=request.full_path.rstrip("?")))


def register_request_hooks(app):
    from .inventory import low_stock_count, low_stock_query

    @app.after_request
    def set_security_headers(response):
        headers = response.headers
        headers.setdefault("Content-Security-Policy", CONTENT_SECURITY_POLICY)
        headers["X-Frame-Options"] = "DENY"
        headers["X-Content-Type-Options"] = "nosniff"
        headers["Referrer-Policy"] = "strict-origin-when-cross-origin"
        headers["Permissions-Policy"] = "camera=(), microphone=(), geolocation=()"
        if app.config.get("SESSION_COOKIE_SECURE"):
            headers["Strict-Transport-Security"] = "max-age=31536000; includeSubDomains"
        # Stops the back button from showing inventory pages after logout.
        if current_user.is_authenticated and response.mimetype == "text/html":
            headers["Cache-Control"] = "no-store"
        return response

    @app.context_processor
    def inject_globals():
        context = {
            "app_name": APP_NAME,
            "store_label": app.config["STORE_LABEL"],
            "Role": Role,
            "MovementType": MovementType,
            "AdjustReason": AdjustReason,
        }
        if current_user.is_authenticated:
            context["alert_count"] = low_stock_count()
            context["alert_items"] = db.session.scalars(low_stock_query().limit(6)).all()
        return context
