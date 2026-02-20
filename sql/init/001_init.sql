BEGIN;

-- Extensions (safe)
CREATE EXTENSION IF NOT EXISTS pgcrypto;
CREATE EXTENSION IF NOT EXISTS citext;

-- =========================
-- 1) Identity (users, sessions, MFA)  [PASSWORDLESS + COMPAT]
-- =========================

CREATE TABLE IF NOT EXISTS users (
  id              uuid PRIMARY KEY DEFAULT gen_random_uuid(),
  email           citext UNIQUE,                  -- ✅ nullable for passwordless / whatsapp-only
  whatsappnumber  text,                          -- ✅ added for your current AuthService
  email_verified  boolean NOT NULL DEFAULT false,
  status          text NOT NULL DEFAULT 'active', -- active|disabled
  locked_until    timestamptz,
  failed_logins   int NOT NULL DEFAULT 0,
  created_at      timestamptz NOT NULL DEFAULT now(),
  last_activity   timestamptz,
  updated_at      timestamptz NOT NULL DEFAULT now()
);

-- Unique whatsapp (nullable-safe)
DO $$
BEGIN
  IF NOT EXISTS (
    SELECT 1 FROM pg_indexes WHERE indexname = 'users_whatsappnumber_uq'
  ) THEN
    CREATE UNIQUE INDEX users_whatsappnumber_uq
      ON users (whatsappnumber)
      WHERE whatsappnumber IS NOT NULL;
  END IF;
END $$;

CREATE INDEX IF NOT EXISTS users_email_idx ON users (email);

-- Ensure at least one identifier exists (email OR whatsappnumber)
DO $$
BEGIN
  IF NOT EXISTS (
    SELECT 1 FROM pg_constraint WHERE conname = 'users_identifier_present_chk'
  ) THEN
    ALTER TABLE users
      ADD CONSTRAINT users_identifier_present_chk
      CHECK (
        (email IS NOT NULL AND length(trim(email::text)) > 0)
        OR
        (whatsappnumber IS NOT NULL AND length(trim(whatsappnumber)) > 0)
      );
  END IF;
END $$;

-- =========================
-- Hosted UI sessions  [COMPAT WITH YOUR CODE]
-- Your AuthService uses: user_sessions(session_hash, exp, revoked_at, ip, created_at)
-- This schema supports BOTH: exp and expires_at
-- =========================

CREATE TABLE IF NOT EXISTS user_sessions (
  id            uuid PRIMARY KEY DEFAULT gen_random_uuid(),
  user_id       uuid NOT NULL REFERENCES users(id) ON DELETE CASCADE,
  session_hash  text NOT NULL UNIQUE,  -- hash(cookie_value)
  ip            inet,
  user_agent    text,
  exp           timestamptz,           -- ✅ for your existing C++ code
  expires_at    timestamptz,           -- ✅ for future/new code
  created_at    timestamptz NOT NULL DEFAULT now(),
  revoked_at    timestamptz
);

-- Backfill sync if either column is present but empty
UPDATE user_sessions SET exp = expires_at
WHERE exp IS NULL AND expires_at IS NOT NULL;

UPDATE user_sessions SET expires_at = exp
WHERE expires_at IS NULL AND exp IS NOT NULL;

CREATE INDEX IF NOT EXISTS user_sessions_user_idx ON user_sessions(user_id);
CREATE INDEX IF NOT EXISTS user_sessions_exp_idx ON user_sessions(exp);
CREATE INDEX IF NOT EXISTS user_sessions_expires_at_idx ON user_sessions(expires_at);

-- =========================
-- TOTP MFA
-- =========================
CREATE TABLE IF NOT EXISTS mfa_totp (
  user_id        uuid PRIMARY KEY REFERENCES users(id) ON DELETE CASCADE,
  secret_enc     bytea NOT NULL,   -- encrypted secret
  enabled        boolean NOT NULL DEFAULT false,
  created_at     timestamptz NOT NULL DEFAULT now(),
  enabled_at     timestamptz
);

-- OTP challenges (email|sms|whatsapp)
CREATE TABLE IF NOT EXISTS mfa_otp_challenges (
  id            uuid PRIMARY KEY DEFAULT gen_random_uuid(),
  user_id       uuid REFERENCES users(id) ON DELETE CASCADE,
  channel       text NOT NULL,              -- email|sms|whatsapp
  code_hash     text NOT NULL,              -- hash(otp)
  expires_at    timestamptz NOT NULL,
  consumed_at   timestamptz,
  created_at    timestamptz NOT NULL DEFAULT now()
);

CREATE INDEX IF NOT EXISTS mfa_otp_exp_idx ON mfa_otp_challenges(expires_at);

-- Email verification + password reset (still useful for email flows)
CREATE TABLE IF NOT EXISTS email_verifications (
  id           uuid PRIMARY KEY DEFAULT gen_random_uuid(),
  user_id      uuid NOT NULL REFERENCES users(id) ON DELETE CASCADE,
  token_hash   text NOT NULL UNIQUE,
  expires_at   timestamptz NOT NULL,
  consumed_at  timestamptz,
  created_at   timestamptz NOT NULL DEFAULT now()
);

CREATE TABLE IF NOT EXISTS password_resets (
  id           uuid PRIMARY KEY DEFAULT gen_random_uuid(),
  user_id      uuid NOT NULL REFERENCES users(id) ON DELETE CASCADE,
  token_hash   text NOT NULL UNIQUE,
  expires_at   timestamptz NOT NULL,
  consumed_at  timestamptz,
  created_at   timestamptz NOT NULL DEFAULT now()
);

-- =========================
-- Compatibility tables for your current AuthService code
-- =========================
CREATE TABLE IF NOT EXISTS auth_challenges (
  challenge_id text PRIMARY KEY,
  identifier   text NOT NULL,
  otp_hash     text NOT NULL,
  exp          timestamptz NOT NULL,
  attempts     int NOT NULL DEFAULT 0,
  ip           inet,
  created_at   timestamptz NOT NULL DEFAULT now()
);

CREATE INDEX IF NOT EXISTS auth_challenges_exp_idx ON auth_challenges(exp);

-- =========================
-- 2) OAuth (clients, redirect URIs, scopes, consent, codes, tokens)
-- =========================

CREATE TABLE IF NOT EXISTS oauth_clients (
  id                  uuid PRIMARY KEY DEFAULT gen_random_uuid(),
  client_id           text UNIQUE NOT NULL,
  client_secret_hash  text,                 -- null for public clients
  client_type         text NOT NULL,        -- public|confidential
  name                text NOT NULL,
  allowed_grants      text[] NOT NULL,
  created_at          timestamptz NOT NULL DEFAULT now(),
  updated_at          timestamptz NOT NULL DEFAULT now(),
  disabled_at         timestamptz
);

CREATE TABLE IF NOT EXISTS oauth_redirect_uris (
  id          uuid PRIMARY KEY DEFAULT gen_random_uuid(),
  client_id   uuid NOT NULL REFERENCES oauth_clients(id) ON DELETE CASCADE,
  uri         text NOT NULL,
  UNIQUE(client_id, uri)
);

CREATE TABLE IF NOT EXISTS oauth_scopes (
  scope       text PRIMARY KEY,
  description text
);

CREATE TABLE IF NOT EXISTS oauth_client_scopes (
  client_id   uuid NOT NULL REFERENCES oauth_clients(id) ON DELETE CASCADE,
  scope       text NOT NULL REFERENCES oauth_scopes(scope) ON DELETE CASCADE,
  PRIMARY KEY(client_id, scope)
);

CREATE TABLE IF NOT EXISTS oauth_consents (
  user_id     uuid NOT NULL REFERENCES users(id) ON DELETE CASCADE,
  client_id   uuid NOT NULL REFERENCES oauth_clients(id) ON DELETE CASCADE,
  scopes      text[] NOT NULL,
  created_at  timestamptz NOT NULL DEFAULT now(),
  updated_at  timestamptz NOT NULL DEFAULT now(),
  PRIMARY KEY(user_id, client_id)
);

CREATE TABLE IF NOT EXISTS oauth_auth_codes (
  code_hash              text PRIMARY KEY,     -- hash(code)
  client_id              uuid NOT NULL REFERENCES oauth_clients(id) ON DELETE CASCADE,
  user_id                uuid NOT NULL REFERENCES users(id) ON DELETE CASCADE,
  redirect_uri           text NOT NULL,
  scopes                 text[] NOT NULL,
  code_challenge         text NOT NULL,
  code_challenge_method  text NOT NULL DEFAULT 'S256',
  nonce                  text,
  expires_at             timestamptz NOT NULL,
  consumed_at            timestamptz
);

CREATE INDEX IF NOT EXISTS oauth_codes_exp_idx ON oauth_auth_codes(expires_at);

CREATE TABLE IF NOT EXISTS oauth_refresh_tokens (
  id              uuid PRIMARY KEY DEFAULT gen_random_uuid(),
  token_hash      text UNIQUE NOT NULL,        -- hash(refresh_token)
  user_id         uuid REFERENCES users(id) ON DELETE CASCADE,
  client_id       uuid NOT NULL REFERENCES oauth_clients(id) ON DELETE CASCADE,
  scopes          text[] NOT NULL,
  rotated_from    uuid REFERENCES oauth_refresh_tokens(id),
  created_at      timestamptz NOT NULL DEFAULT now(),
  last_used_at    timestamptz,
  expires_at      timestamptz NOT NULL,
  revoked_at      timestamptz
);

CREATE INDEX IF NOT EXISTS oauth_rt_user_idx ON oauth_refresh_tokens(user_id);
CREATE INDEX IF NOT EXISTS oauth_rt_client_idx ON oauth_refresh_tokens(client_id);
CREATE INDEX IF NOT EXISTS oauth_rt_exp_idx ON oauth_refresh_tokens(expires_at);

CREATE TABLE IF NOT EXISTS oauth_device_codes (
  device_code_hash  text PRIMARY KEY,
  user_code         text UNIQUE NOT NULL,
  client_id         uuid NOT NULL REFERENCES oauth_clients(id) ON DELETE CASCADE,
  scopes            text[] NOT NULL,
  user_id           uuid REFERENCES users(id) ON DELETE SET NULL,
  status            text NOT NULL DEFAULT 'pending', -- pending|approved|denied
  expires_at        timestamptz NOT NULL,
  created_at        timestamptz NOT NULL DEFAULT now()
);

-- =========================
-- 3) Crypto & JWKS (key rotation)
-- =========================

CREATE TABLE IF NOT EXISTS signing_keys (
  kid           text PRIMARY KEY,
  alg           text NOT NULL,          -- EdDSA or ES256
  public_jwk     jsonb NOT NULL,
  private_enc    bytea NOT NULL,
  not_before     timestamptz NOT NULL DEFAULT now(),
  expires_at     timestamptz,
  status         text NOT NULL DEFAULT 'active' -- active|retiring|retired
);

CREATE INDEX IF NOT EXISTS signing_keys_status_idx ON signing_keys(status);

-- =========================
-- 4) Audit logs
-- =========================

CREATE TABLE IF NOT EXISTS audit_logs (
  id          uuid PRIMARY KEY DEFAULT gen_random_uuid(),
  event_type  text NOT NULL,
  user_id     uuid REFERENCES users(id) ON DELETE SET NULL,
  client_id   uuid REFERENCES oauth_clients(id) ON DELETE SET NULL,
  ip          inet,
  user_agent  text,
  details     jsonb,
  created_at  timestamptz NOT NULL DEFAULT now()
);

CREATE INDEX IF NOT EXISTS audit_logs_ts_idx ON audit_logs(created_at);
CREATE INDEX IF NOT EXISTS audit_logs_user_idx ON audit_logs(user_id);
CREATE INDEX IF NOT EXISTS audit_logs_client_idx ON audit_logs(client_id);

COMMIT;
