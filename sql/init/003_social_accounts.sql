-- =====================================================================
-- SchichtID Migration 003 — Social / External Accounts
-- Supports: Google, Apple, Facebook, GitHub, Microsoft,
--           Discord, LinkedIn, Twitter/X, Slack, WhatsApp (Meta)
-- =====================================================================

-- Run idempotently
DO $$ BEGIN

-- -----------------------------------------------
-- external_accounts
-- Links SchichtID users to third-party OAuth providers.
-- One user can link multiple providers.
-- -----------------------------------------------
CREATE TABLE IF NOT EXISTS external_accounts (
  id                 uuid        PRIMARY KEY DEFAULT gen_random_uuid(),
  user_id            uuid        NOT NULL REFERENCES users(id) ON DELETE CASCADE,
  provider           text        NOT NULL,             -- 'google','apple','facebook','github','microsoft','discord','linkedin','twitter','slack','whatsapp'
  provider_user_id   text        NOT NULL,             -- Unique ID from the provider
  email              text,                             -- Email returned by provider (may differ from main email)
  display_name       text,
  picture_url        text,
  locale             text,
  access_token_enc   bytea,                            -- Encrypted provider access token (for re-auth)
  refresh_token_enc  bytea,                            -- Encrypted provider refresh token
  token_expires_at   timestamptz,
  raw_profile        jsonb        DEFAULT '{}',        -- Full provider profile JSON
  linked_at          timestamptz  DEFAULT now(),
  last_used_at       timestamptz,
  updated_at         timestamptz  DEFAULT now(),

  UNIQUE(provider, provider_user_id)
);

-- Lookup by user_id
CREATE INDEX IF NOT EXISTS idx_external_accounts_user_id
  ON external_accounts(user_id);

-- Lookup by provider + provider_user_id (login flow)
CREATE UNIQUE INDEX IF NOT EXISTS idx_external_accounts_provider_uid
  ON external_accounts(provider, provider_user_id);

-- Lookup by email per provider (account merging)
CREATE INDEX IF NOT EXISTS idx_external_accounts_email
  ON external_accounts(lower(email)) WHERE email IS NOT NULL;

-- -----------------------------------------------
-- whatsapp_sessions
-- WhatsApp OTP session tracking via Meta Cloud API.
-- Separate from auth_challenges to track Meta-specific state.
-- -----------------------------------------------
CREATE TABLE IF NOT EXISTS whatsapp_otp_sessions (
  session_id         text        PRIMARY KEY,          -- Random token returned to client
  phone_number       text        NOT NULL,             -- E.164 format: +1234567890
  otp_hash           text        NOT NULL,             -- SHA-256 of the 6-digit OTP
  message_id         text,                             -- Meta API message ID (for status tracking)
  attempts           int         NOT NULL DEFAULT 0,
  ip                 inet,
  user_agent         text,
  expires_at         timestamptz NOT NULL,
  consumed_at        timestamptz,                      -- Set when OTP is verified
  created_at         timestamptz DEFAULT now()
);

CREATE INDEX IF NOT EXISTS idx_whatsapp_otp_phone
  ON whatsapp_otp_sessions(phone_number, expires_at);

-- -----------------------------------------------
-- social_link_states
-- CSRF state tokens for social OAuth flows.
-- Stores the 'state' param to validate callbacks.
-- -----------------------------------------------
CREATE TABLE IF NOT EXISTS social_link_states (
  state              text        PRIMARY KEY,          -- Random CSRF state value
  provider           text        NOT NULL,
  redirect_uri       text,                             -- Where to send user after login
  user_id            uuid        REFERENCES users(id) ON DELETE CASCADE, -- Set if linking to existing account
  code_verifier      text,                             -- For PKCE providers (Twitter/X)
  nonce              text,                             -- For OIDC providers (Apple, Google)
  created_at         timestamptz DEFAULT now(),
  expires_at         timestamptz NOT NULL DEFAULT (now() + interval '10 minutes')
);

CREATE INDEX IF NOT EXISTS idx_social_link_states_expires
  ON social_link_states(expires_at);

-- -----------------------------------------------
-- social_login_events
-- Audit log specifically for social login events.
-- -----------------------------------------------
CREATE TABLE IF NOT EXISTS social_login_events (
  id                 uuid        PRIMARY KEY DEFAULT gen_random_uuid(),
  user_id            uuid        REFERENCES users(id) ON DELETE SET NULL,
  provider           text        NOT NULL,
  provider_user_id   text,
  event_type         text        NOT NULL,             -- 'linked','login','unlinked','error'
  ip                 inet,
  user_agent         text,
  error_message      text,
  created_at         timestamptz DEFAULT now()
);

CREATE INDEX IF NOT EXISTS idx_social_login_events_user
  ON social_login_events(user_id, created_at DESC);

CREATE INDEX IF NOT EXISTS idx_social_login_events_provider
  ON social_login_events(provider, event_type, created_at DESC);

-- -----------------------------------------------
-- Extend users table with social login fields
-- -----------------------------------------------
ALTER TABLE users ADD COLUMN IF NOT EXISTS
  avatar_url text;

ALTER TABLE users ADD COLUMN IF NOT EXISTS
  locale text DEFAULT 'en';

ALTER TABLE users ADD COLUMN IF NOT EXISTS
  phone_number text;

ALTER TABLE users ADD COLUMN IF NOT EXISTS
  phone_verified boolean DEFAULT false;

ALTER TABLE users ADD COLUMN IF NOT EXISTS
  primary_provider text DEFAULT 'passwordless'; -- 'passwordless','google','apple','facebook','github','whatsapp',...

-- -----------------------------------------------
-- Cleanup: purge expired social link states
-- (Call periodically from audit:purge or a cron)
-- -----------------------------------------------
CREATE OR REPLACE FUNCTION cleanup_expired_social_states()
RETURNS void LANGUAGE plpgsql AS $$
BEGIN
  DELETE FROM social_link_states WHERE expires_at < now();
  DELETE FROM whatsapp_otp_sessions WHERE expires_at < now() - interval '1 hour';
END;
$$;

END $$;
