import os
from datetime import timedelta


def _database_url():
    url = os.environ.get("DATABASE_URL", "sqlite:///stockroom.db")
    # Some hosts still hand out the old "postgres://" scheme, which
    # SQLAlchemy 1.4+ no longer accepts.
    if url.startswith("postgres://"):
        url = url.replace("postgres://", "postgresql://", 1)
    return url


class Config:
    SECRET_KEY = os.environ.get("SECRET_KEY", "dev-insecure-key")
    SQLALCHEMY_DATABASE_URI = _database_url()
    SQLALCHEMY_ENGINE_OPTIONS = {"pool_pre_ping": True}

    SESSION_COOKIE_HTTPONLY = True
    SESSION_COOKIE_SAMESITE = "Lax"
    REMEMBER_COOKIE_HTTPONLY = True
    REMEMBER_COOKIE_SAMESITE = "Lax"
    REMEMBER_COOKIE_DURATION = timedelta(days=7)
    PERMANENT_SESSION_LIFETIME = timedelta(hours=8)

    WTF_CSRF_TIME_LIMIT = None  # tie the token to the session instead of a clock

    MAX_FAILED_LOGINS = 5
    LOCKOUT_MINUTES = 15
    ITEMS_PER_PAGE = 20

    # Printed under the STOCKROOM sign in the sidebar and on the sign-in screen.
    STORE_LABEL = os.environ.get("STORE_LABEL", "Hyderabad store")

    @classmethod
    def init_app(cls, app):
        pass


class DevelopmentConfig(Config):
    DEBUG = True


class TestingConfig(Config):
    TESTING = True
    SECRET_KEY = "test-secret"
    SQLALCHEMY_DATABASE_URI = "sqlite://"
    SQLALCHEMY_ENGINE_OPTIONS = {}
    WTF_CSRF_ENABLED = False


class ProductionConfig(Config):
    SESSION_COOKIE_SECURE = True
    REMEMBER_COOKIE_SECURE = True

    @classmethod
    def init_app(cls, app):
        # Falling back to the dev key in production would let anyone forge
        # session cookies, so refuse to boot instead.
        if not os.environ.get("SECRET_KEY"):
            raise RuntimeError("SECRET_KEY must be set when APP_CONFIG=production")


configs = {
    "development": DevelopmentConfig,
    "testing": TestingConfig,
    "production": ProductionConfig,
}
