BEGIN;

-- =========================
-- Rate limiting
-- =========================
CREATE TABLE IF NOT EXISTS rate_limits (
  id            uuid PRIMARY KEY DEFAULT gen_random_uuid(),
  key           text NOT NULL,          -- e.g. "challenge:ip:1.2.3.4" or "challenge:ident:user@x.com"
  window_start  timestamptz NOT NULL DEFAULT now(),
  hit_count     int NOT NULL DEFAULT 1,
  UNIQUE(key, window_start)
);

CREATE INDEX IF NOT EXISTS rate_limits_key_idx ON rate_limits(key);
CREATE INDEX IF NOT EXISTS rate_limits_window_idx ON rate_limits(window_start);

-- Cleanup old rate limit entries (use pg_cron or app-level cleanup)
-- DELETE FROM rate_limits WHERE window_start < now() - interval '1 hour';

-- =========================
-- User profiles (extended identity)
-- =========================
ALTER TABLE users ADD COLUMN IF NOT EXISTS display_name text;
ALTER TABLE users ADD COLUMN IF NOT EXISTS avatar_url text;
ALTER TABLE users ADD COLUMN IF NOT EXISTS locale text DEFAULT 'en';
ALTER TABLE users ADD COLUMN IF NOT EXISTS timezone text DEFAULT 'UTC';
ALTER TABLE users ADD COLUMN IF NOT EXISTS metadata jsonb DEFAULT '{}'::jsonb;

-- User roles
CREATE TABLE IF NOT EXISTS roles (
  id          uuid PRIMARY KEY DEFAULT gen_random_uuid(),
  name        text UNIQUE NOT NULL,
  description text,
  created_at  timestamptz NOT NULL DEFAULT now()
);

CREATE TABLE IF NOT EXISTS user_roles (
  user_id   uuid NOT NULL REFERENCES users(id) ON DELETE CASCADE,
  role_id   uuid NOT NULL REFERENCES roles(id) ON DELETE CASCADE,
  granted_at timestamptz NOT NULL DEFAULT now(),
  granted_by uuid REFERENCES users(id) ON DELETE SET NULL,
  PRIMARY KEY(user_id, role_id)
);

CREATE INDEX IF NOT EXISTS user_roles_user_idx ON user_roles(user_id);
CREATE INDEX IF NOT EXISTS user_roles_role_idx ON user_roles(role_id);

-- Permissions
CREATE TABLE IF NOT EXISTS permissions (
  id          uuid PRIMARY KEY DEFAULT gen_random_uuid(),
  name        text UNIQUE NOT NULL,       -- e.g. "users:read", "admin:manage"
  description text,
  created_at  timestamptz NOT NULL DEFAULT now()
);

CREATE TABLE IF NOT EXISTS role_permissions (
  role_id       uuid NOT NULL REFERENCES roles(id) ON DELETE CASCADE,
  permission_id uuid NOT NULL REFERENCES permissions(id) ON DELETE CASCADE,
  PRIMARY KEY(role_id, permission_id)
);

-- API keys (machine-to-machine)
CREATE TABLE IF NOT EXISTS api_keys (
  id            uuid PRIMARY KEY DEFAULT gen_random_uuid(),
  user_id       uuid REFERENCES users(id) ON DELETE CASCADE,
  name          text NOT NULL,
  key_hash      text UNIQUE NOT NULL,           -- sha256(api_key)
  key_prefix    text NOT NULL,                  -- first 8 chars for display
  scopes        text[] NOT NULL DEFAULT '{}',
  last_used_at  timestamptz,
  expires_at    timestamptz,
  revoked_at    timestamptz,
  created_at    timestamptz NOT NULL DEFAULT now()
);

CREATE INDEX IF NOT EXISTS api_keys_user_idx ON api_keys(user_id);
CREATE INDEX IF NOT EXISTS api_keys_hash_idx ON api_keys(key_hash);

-- Login history
CREATE TABLE IF NOT EXISTS login_history (
  id          uuid PRIMARY KEY DEFAULT gen_random_uuid(),
  user_id     uuid NOT NULL REFERENCES users(id) ON DELETE CASCADE,
  ip          inet,
  user_agent  text,
  method      text NOT NULL,    -- email_otp, whatsapp_otp, totp, oauth
  success     boolean NOT NULL,
  failure_reason text,
  created_at  timestamptz NOT NULL DEFAULT now()
);

CREATE INDEX IF NOT EXISTS login_history_user_idx ON login_history(user_id);
CREATE INDEX IF NOT EXISTS login_history_ts_idx ON login_history(created_at);

-- Webhooks
CREATE TABLE IF NOT EXISTS webhooks (
  id            uuid PRIMARY KEY DEFAULT gen_random_uuid(),
  user_id       uuid REFERENCES users(id) ON DELETE CASCADE,  -- null = system-level
  url           text NOT NULL,
  secret_hash   text NOT NULL,
  events        text[] NOT NULL,        -- e.g. {"user.created", "session.revoked"}
  active        boolean NOT NULL DEFAULT true,
  created_at    timestamptz NOT NULL DEFAULT now(),
  updated_at    timestamptz NOT NULL DEFAULT now()
);

CREATE INDEX IF NOT EXISTS webhooks_user_idx ON webhooks(user_id);

-- Webhook delivery log
CREATE TABLE IF NOT EXISTS webhook_deliveries (
  id            uuid PRIMARY KEY DEFAULT gen_random_uuid(),
  webhook_id    uuid NOT NULL REFERENCES webhooks(id) ON DELETE CASCADE,
  event_type    text NOT NULL,
  payload       jsonb NOT NULL,
  response_code int,
  response_body text,
  delivered_at  timestamptz,
  attempts      int NOT NULL DEFAULT 0,
  next_retry_at timestamptz,
  created_at    timestamptz NOT NULL DEFAULT now()
);

CREATE INDEX IF NOT EXISTS webhook_deliveries_webhook_idx ON webhook_deliveries(webhook_id);

-- TOTP recovery codes
CREATE TABLE IF NOT EXISTS totp_recovery_codes (
  id          uuid PRIMARY KEY DEFAULT gen_random_uuid(),
  user_id     uuid NOT NULL REFERENCES users(id) ON DELETE CASCADE,
  code_hash   text NOT NULL,
  used_at     timestamptz,
  created_at  timestamptz NOT NULL DEFAULT now()
);

CREATE INDEX IF NOT EXISTS totp_recovery_user_idx ON totp_recovery_codes(user_id);

-- Seed default roles
INSERT INTO roles (name, description) VALUES
  ('admin', 'Full system administrator'),
  ('user', 'Standard user'),
  ('service', 'Service account')
ON CONFLICT (name) DO NOTHING;

-- Seed default permissions
INSERT INTO permissions (name, description) VALUES
  ('users:read',       'Read user profiles'),
  ('users:write',      'Create/update user profiles'),
  ('users:delete',     'Delete users'),
  ('users:admin',      'Full user admin'),
  ('sessions:read',    'Read sessions'),
  ('sessions:revoke',  'Revoke sessions'),
  ('roles:read',       'Read roles'),
  ('roles:write',      'Create/update roles'),
  ('roles:assign',     'Assign/revoke roles'),
  ('keys:read',        'Read signing keys'),
  ('keys:rotate',      'Rotate signing keys'),
  ('oauth:manage',     'Manage OAuth clients'),
  ('audit:read',       'Read audit logs'),
  ('webhooks:manage',  'Manage webhooks'),
  ('api_keys:manage',  'Manage API keys')
ON CONFLICT (name) DO NOTHING;

-- Grant admin role all permissions
INSERT INTO role_permissions (role_id, permission_id)
SELECT r.id, p.id FROM roles r, permissions p WHERE r.name = 'admin'
ON CONFLICT DO NOTHING;

COMMIT;
