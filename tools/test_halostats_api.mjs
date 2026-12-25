/**
 * Standalone Node.js ESM test suite for HaloStats.cc (FaberCE v2.19.0)
 * Exercises security.js, /api/stats, /api/social, and 96-challenge deck rotation
 * against an in-memory SQLite-style D1 mock DB (plus pure-memory mode).
 */

import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { pathToFileURL } from "node:url";

const WEB_ROOT = [
  "C:/Users/LeviB/Projects/FaberSuite/FaberOnline/FaberOnline - Testing/web/faberlive",
  "C:/Users/LeviB/Projects/FaberSuite/FaberOnline/FaberOnline - Main/web/faberlive",
  "C:/Users/LeviB/Projects/FaberCE/halostats-web",
].find((p) => fs.existsSync(path.join(p, "functions/_lib/security.js"))) || "C:/Users/LeviB/Projects/FaberCE/halostats-web";
const secUrl = pathToFileURL(path.join(WEB_ROOT, "functions/_lib/security.js")).href;
const statsUrl = pathToFileURL(path.join(WEB_ROOT, "functions/api/stats.js")).href;
const socialUrl = pathToFileURL(path.join(WEB_ROOT, "functions/api/social.js")).href;

const security = await import(secUrl);
const statsApi = await import(statsUrl);
const socialApi = await import(socialUrl);

// Minimal in-memory D1 mock supporting spartan_profiles, user_accounts, user_linked_devices,
// player_signing_keys, match_attestations, social_presence, social_friends, social_messages, social_invites.
function createMockD1() {
  const tables = {
    spartan_profiles: new Map(),
    user_accounts: new Map(),
    user_linked_devices: new Map(),
    player_signing_keys: new Map(),
    ed25519_challenges: new Map(),
    match_attestations: new Map(),
    social_presence: new Map(),
    social_friends: new Map(),
    social_messages: [],
    social_invites: []
  };

  function makeStmt(sql, bound = []) {
    const s = sql.replace(/\s+/g, " ").trim();
    const bindFn = (...args) => makeStmt(sql, args);

    async function run() {
      if (s.startsWith("CREATE TABLE") || s.startsWith("CREATE INDEX") || s.startsWith("ALTER TABLE")) {
        return { success: true };
      }
      if (s.startsWith("INSERT OR REPLACE INTO ed25519_challenges")) {
        tables.ed25519_challenges.set(bound[0], { nonce: bound[0], expires_at: bound[1] });
        return { success: true };
      }
      if (s.startsWith("DELETE FROM ed25519_challenges")) {
        tables.ed25519_challenges.delete(bound[0]);
        return { success: true };
      }
      if (s.startsWith("INSERT INTO player_signing_keys")) {
        if (bound.length >= 5) {
          tables.player_signing_keys.set(bound[0], {
            player_id: bound[0],
            secret_hex: bound[1],
            ed25519_pubkey: bound[2],
            first_seen_ts: bound[3],
            last_seen_ts: bound[4]
          });
        } else {
          tables.player_signing_keys.set(bound[0], {
            player_id: bound[0],
            secret_hex: bound[1],
            ed25519_pubkey: "",
            first_seen_ts: bound[2],
            last_seen_ts: bound[3]
          });
        }
        return { success: true };
      }
      if (s.startsWith("UPDATE player_signing_keys SET last_seen_ts")) {
        if (bound.length >= 3) {
          const r = tables.player_signing_keys.get(bound[2]);
          if (r) {
            r.last_seen_ts = bound[0];
            if (!r.ed25519_pubkey && bound[1]) r.ed25519_pubkey = bound[1];
          }
        } else {
          const r = tables.player_signing_keys.get(bound[1]);
          if (r) r.last_seen_ts = bound[0];
        }
        return { success: true };
      }
      if (s.startsWith("DELETE FROM player_signing_keys")) {
        tables.player_signing_keys.delete(bound[0]);
        return { success: true };
      }
      if (s.startsWith("INSERT INTO user_accounts")) {
        tables.user_accounts.set(bound[0], {
          user_id: bound[0],
          username: bound[1],
          profile_name: bound[2],
          password_hash: bound[3],
          session_token: bound[4],
          is_admin: 0,
          created_at: bound[5]
        });
        return { success: true };
      }
      if (s.startsWith("UPDATE user_accounts SET session_token = ?1, password_hash = ?2")) {
        const r = tables.user_accounts.get(bound[2]);
        if (r) {
          r.session_token = bound[0];
          r.password_hash = bound[1];
        }
        return { success: true };
      }
      if (s.startsWith("UPDATE user_accounts SET session_token = ?1 WHERE")) {
        const r = tables.user_accounts.get(bound[1]);
        if (r) r.session_token = bound[0];
        return { success: true };
      }
      if (s.startsWith("UPDATE user_accounts SET profile_name")) {
        const r = tables.user_accounts.get(bound[1]);
        if (r) r.profile_name = bound[0];
        return { success: true };
      }
      if (s.startsWith("INSERT INTO user_linked_devices")) {
        tables.user_linked_devices.set(String(bound[0]).toUpperCase(), {
          device_id: String(bound[0]).toUpperCase(),
          user_id: bound[1],
          device_label: bound[2],
          linked_at: new Date().toISOString()
        });
        return { success: true };
      }
      if (s.startsWith("DELETE FROM user_linked_devices WHERE upper(device_id)")) {
        tables.user_linked_devices.delete(String(bound[0]).toUpperCase());
        return { success: true };
      }
      if (s.startsWith("INSERT INTO spartan_profiles")) {
        const pid = String(bound[0]).toUpperCase();
        const prev = tables.spartan_profiles.get(pid);
        const ep = Math.max(prev ? Number(prev.reset_epoch || 0) : 0, Number(bound[8] || 0));
        const resetBump = prev && Number(bound[8] || 0) > Number(prev.reset_epoch || 0);
        tables.spartan_profiles.set(pid, {
          player_id: pid,
          gamertag: bound[1] || (prev ? prev.gamertag : ""),
          firefight_score: resetBump ? (bound[2] || 0) : Math.max(prev ? prev.firefight_score : 0, bound[2] || 0),
          total_kills: resetBump ? (bound[3] || 0) : Math.max(prev ? prev.total_kills : 0, bound[3] || 0),
          achievement_score: Math.max(prev ? prev.achievement_score : 0, bound[4] || 0),
          link_code: bound[5] || (prev ? prev.link_code : ""),
          link_code_expires_at: bound[6] > 0 ? bound[6] : (prev ? prev.link_code_expires_at : 0),
          ed25519_pubkey: bound[7] || (prev ? (prev.ed25519_pubkey || "") : ""),
          reset_epoch: ep,
          visibility: (prev && prev.visibility) ? prev.visibility : (bound[9] || "public"),
          payload_json: bound[10],
          updated_at: new Date().toISOString()
        });
        return { success: true };
      }
      if (s.startsWith("UPDATE spartan_profiles SET link_code = ''")) {
        const r = tables.spartan_profiles.get(String(bound[0]).toUpperCase());
        if (r) {
          r.link_code = "";
          r.link_code_expires_at = 0;
        }
        return { success: true };
      }
      if (s.startsWith("UPDATE spartan_profiles SET firefight_score = ?1")) {
        const r = tables.spartan_profiles.get(String(bound[5]).toUpperCase());
        if (r) {
          r.firefight_score = bound[0];
          r.total_kills = bound[1];
          r.achievement_score = bound[2];
          r.reset_epoch = bound[3];
          r.payload_json = bound[4];
          r.updated_at = new Date().toISOString();
        }
        return { success: true };
      }
      if (s.startsWith("UPDATE spartan_profiles SET visibility = ?1")) {
        const r = tables.spartan_profiles.get(String(bound[2]).toUpperCase());
        if (r) {
          r.visibility = bound[0];
          r.payload_json = bound[1];
          r.updated_at = new Date().toISOString();
        }
        return { success: true };
      }
      if (s.startsWith("DELETE FROM spartan_profiles")) {
        tables.spartan_profiles.delete(String(bound[0]).toUpperCase());
        return { success: true };
      }
      if (s.startsWith("DELETE FROM social_presence")) {
        tables.social_presence.delete(String(bound[0]).toUpperCase());
        return { success: true };
      }
      if (s.startsWith("INSERT INTO match_attestations")) {
        const key = `${bound[0]}|${bound[1]}`;
        tables.match_attestations.set(key, {
          match_id: bound[0],
          player_id: bound[1],
          map_name: bound[2],
          player_count: bound[3],
          won: bound[4],
          kills: bound[5],
          deaths: bound[6],
          score: bound[7],
          is_host: bound[8],
          created_at: bound[9]
        });
        return { success: true };
      }
      if (s.startsWith("INSERT INTO social_presence")) {
        tables.social_presence.set(String(bound[0]).toUpperCase(), {
          player_id: String(bound[0]).toUpperCase(),
          gamertag: bound[1],
          friend_code: bound[2],
          activity: bound[3],
          presence_status: bound[4] || "online",
          join_address: bound[5],
          players_cur: bound[6],
          players_max: bound[7],
          country_idx: bound[8],
          clan_tag: bound[9],
          emblem_json: bound[10],
          armor_json: bound[11],
          last_seen_ts: bound[12]
        });
        return { success: true };
      }
      if (s.startsWith("UPDATE social_presence SET gamertag")) {
        const r = tables.social_presence.get(String(bound[1]).toUpperCase());
        if (r) r.gamertag = bound[0];
        return { success: true };
      }
      if (s.startsWith("INSERT INTO social_messages")) {
        tables.social_messages.push({
          id: tables.social_messages.length + 1,
          channel: bound[0],
          sender_id: bound[1],
          sender_name: bound[2],
          target_id: bound[3],
          country_idx: bound[4],
          clan_tag: bound[5],
          body: bound[6],
          join_code: bound[7],
          ts: bound[8]
        });
        return { success: true };
      }
      if (s.startsWith("INSERT INTO social_friends")) {
        const k = `${bound[0]}|${bound[1]}`;
        const prev = tables.social_friends.get(k);
        tables.social_friends.set(k, {
          user_a: bound[0],
          user_b: bound[1],
          status: prev && prev.status === "accepted" ? "accepted" : "pending",
          requester_id: bound[2],
          created_at: bound[3]
        });
        return { success: true };
      }
      if (s.startsWith("UPDATE social_friends SET status = 'accepted'")) {
        const r = tables.social_friends.get(`${bound[0]}|${bound[1]}`);
        if (r) r.status = "accepted";
        return { success: true };
      }
      if (s.startsWith("DELETE FROM social_friends WHERE user_a = ?1 OR user_b = ?1")) {
        const pid = String(bound[0]).toUpperCase();
        for (const [k, v] of tables.social_friends.entries()) {
          if (v.user_a === pid || v.user_b === pid) tables.social_friends.delete(k);
        }
        return { success: true };
      }
      if (s.startsWith("DELETE FROM social_friends")) {
        tables.social_friends.delete(`${bound[0]}|${bound[1]}`);
        return { success: true };
      }
      if (s.startsWith("INSERT INTO social_invites")) {
        tables.social_invites.push({
          id: tables.social_invites.length + 1,
          from_id: bound[0],
          from_name: bound[1],
          to_id: bound[2],
          map_mode: bound[3],
          join_address: bound[4],
          acked: 0,
          created_at: bound[5]
        });
        return { success: true };
      }
      if (s.startsWith("UPDATE social_invites SET acked = 1")) {
        const iv = tables.social_invites.find((x) => x.id === bound[0] && x.to_id === bound[1]);
        if (iv) iv.acked = 1;
        return { success: true };
      }
      return { success: true };
    }

    async function first() {
      if (s.includes("FROM ed25519_challenges WHERE nonce = ?1")) {
        return tables.ed25519_challenges.get(bound[0]) || null;
      }
      if (s.includes("FROM player_signing_keys WHERE player_id")) {
        return tables.player_signing_keys.get(bound[0]) || null;
      }
      if (s.includes("FROM player_signing_keys WHERE lower(ed25519_pubkey) = ?1")) {
        const want = String(bound[0] || "").toLowerCase();
        for (const row of tables.player_signing_keys.values()) {
          if (String(row.ed25519_pubkey || "").toLowerCase() === want) return { ...row };
        }
        return null;
      }
      if (s.includes("FROM spartan_profiles WHERE lower(ed25519_pubkey) = ?1")) {
        const want = String(bound[0] || "").toLowerCase();
        for (const row of tables.spartan_profiles.values()) {
          if (String(row.ed25519_pubkey || "").toLowerCase() === want) return { ...row };
        }
        return null;
      }
      if (s.includes("FROM user_accounts WHERE lower(username)")) {
        for (const u of tables.user_accounts.values()) {
          if (u.username.toLowerCase() === String(bound[0]).toLowerCase()) return { ...u };
        }
        return null;
      }
      if (s.includes("FROM user_accounts WHERE session_token")) {
        for (const u of tables.user_accounts.values()) {
          if (u.session_token === bound[0]) return { ...u };
        }
        return null;
      }
      if (s.includes("JOIN user_linked_devices")) {
        const d = tables.user_linked_devices.get(String(bound[0]).toUpperCase());
        if (!d) return null;
        const u = tables.user_accounts.get(d.user_id);
        return u ? { ...u } : null;
      }
      if (s.includes("FROM spartan_profiles WHERE link_code = ?1")) {
        for (const p of tables.spartan_profiles.values()) {
          if (p.link_code === bound[0] && p.link_code_expires_at > bound[1]) return { ...p };
        }
        return null;
      }
      if (s.includes("FROM spartan_profiles WHERE player_id = ?1")) {
        return tables.spartan_profiles.get(String(bound[0]).toUpperCase()) || null;
      }
      if (s.includes("FROM spartan_profiles WHERE upper(player_id) = ?1")) {
        for (const p of tables.spartan_profiles.values()) {
          if (p.player_id.toUpperCase() === bound[0] || String(p.gamertag || "").toLowerCase() === bound[1]) {
            return { ...p };
          }
        }
        return null;
      }
      if (s.includes("COUNT(*) AS cnt FROM social_presence")) {
        let cnt = 0;
        for (const p of tables.social_presence.values()) {
          if (p.last_seen_ts >= bound[0] && String(p.presence_status || "online") !== "offline") cnt++;
        }
        return { cnt };
      }
      if (s.includes("FROM social_presence WHERE player_id = ?1")) {
        return tables.social_presence.get(String(bound[0]).toUpperCase()) || null;
      }
      if (s.includes("SELECT emblem_json FROM social_presence WHERE player_id = ?1")) {
        return tables.social_presence.get(String(bound[0]).toUpperCase()) || null;
      }
      if (s.includes("FROM social_presence WHERE upper(player_id) = ?1")) {
        for (const p of tables.social_presence.values()) {
          if (
            p.player_id.toUpperCase() === bound[0] ||
            String(p.friend_code || "").toUpperCase() === bound[0] ||
            String(p.gamertag || "").toLowerCase() === bound[1]
          ) {
            return { ...p };
          }
        }
        return null;
      }
      return null;
    }

    async function all() {
      if (s.includes("FROM user_linked_devices WHERE user_id = ?1")) {
        return {
          results: Array.from(tables.user_linked_devices.values()).filter((d) => d.user_id === bound[0])
        };
      }
      if (s.includes("FROM user_accounts") && !s.includes("WHERE")) {
        return { results: Array.from(tables.user_accounts.values()) };
      }
      if (s.includes("FROM user_linked_devices") && !s.includes("WHERE")) {
        return { results: Array.from(tables.user_linked_devices.values()) };
      }
      if (s.includes("FROM spartan_profiles ORDER BY")) {
        return {
          results: Array.from(tables.spartan_profiles.values())
            .sort((a, b) => b.firefight_score - a.firefight_score)
        };
      }
      if (s.includes("FROM match_attestations WHERE match_id = ?1")) {
        const res = [];
        for (const a of tables.match_attestations.values()) {
          if (a.match_id === bound[0] && a.map_name === bound[1]) res.push({ player_id: a.player_id });
        }
        return { results: res };
      }
      if (s.includes("FROM social_presence WHERE last_seen_ts >=")) {
        const res = [];
        for (const p of tables.social_presence.values()) {
          if (p.last_seen_ts >= bound[0] && String(p.presence_status || "online") !== "offline") res.push({ ...p });
        }
        res.sort((a, b) => {
          const ao = String(a.presence_status || "online") === "online" ? 0 : 1;
          const bo = String(b.presence_status || "online") === "online" ? 0 : 1;
          if (ao !== bo) return ao - bo;
          return Number(b.last_seen_ts || 0) - Number(a.last_seen_ts || 0);
        });
        return { results: res.slice(0, 48) };
      }
      if (s.includes("FROM social_presence ORDER BY")) {
        return { results: Array.from(tables.social_presence.values()) };
      }
      if (s.includes("FROM social_friends WHERE user_a = ?1 OR user_b = ?1")) {
        return {
          results: Array.from(tables.social_friends.values()).filter(
            (r) => r.user_a === bound[0] || r.user_b === bound[0]
          )
        };
      }
      if (s.includes("FROM social_messages")) {
        const pid = bound.length >= 3 ? bound[2] : "";
        const clan = bound.length >= 4 ? String(bound[3] || "").toUpperCase() : "";
        const since = bound[0] || 0;
        const matched = tables.social_messages.filter((m) =>
          m.id > since && (
            m.channel === 0 ||
            (pid && m.channel === 2 && (m.sender_id === pid || m.target_id === pid)) ||
            (clan && m.channel === 3 && String(m.clan_tag || "").toUpperCase() === clan) ||
            (pid && m.channel === 4)
          )
        );
        return { results: [...matched].reverse().slice(0, 96) };
      }
      if (s.includes("FROM social_invites")) {
        return {
          results: tables.social_invites.filter((iv) => iv.to_id === bound[0] && iv.acked === 0)
        };
      }
      return { results: [] };
    }

    return { bind: bindFn, run, first, all };
  }

  return {
    tables,
    prepare: (sql) => makeStmt(sql),
    batch: async (stmts) => {
      const out = [];
      for (const st of stmts) out.push(await st.run());
      return out;
    }
  };
}

async function makeSignedRequest(apiPath, bodyObj, playerId, statsKey, enrollOverride, tsOverride) {
  const rawBody = JSON.stringify(bodyObj);
  const ts = tsOverride !== undefined ? tsOverride : security.nowSec();
  const wireSecret = await security.sha256Hex(`faber_auth_v1:${statsKey}`);
  const bodyHash = await security.sha256Hex(rawBody);
  const canonical = `POST\n${apiPath}\n${ts}\n${playerId}\n${bodyHash}`;
  const sig = await security.hmacSha256Hex(enrollOverride || wireSecret, canonical);
  const headers = new Headers({
    "Content-Type": "application/json",
    "X-Faber-Player": playerId,
    "X-Faber-Ts": String(ts),
    "X-Faber-Enroll": enrollOverride || wireSecret,
    "X-Faber-Sig": sig
  });
  return { rawBody, wireSecret, headers };
}

const DB = createMockD1();
const env = { DB };

// 1. Test TOFU signing, tamper rejection, replay rejection, downgrade rejection, and server-side 1,000G recomputation
{
  const p1 = "DEADBEEF00001111";
  const k1 = "0123456789ABCDEF0123456789ABCDEF";
  const payload1 = {
    device_id: p1,
    gamertag: "Chief117",
    link_code: "482910",
    career_xp: 12500,
    achievement_score: 9999, // spoofed! Server must ignore & recompute 20G!
    achievements: { camp_a10: 1, camp_a30: 1, bogus_key: 1 },
    career: { total_matches: 4, total_kills: 80, total_deaths: 5, total_score: 14000, ranked_matches: 2, ranked_wins: 2, ranked_losses: 0, ranked_points: 4 },
    gametypes: {
      slayer: { matches: 3, wins: 2, kills: 45, deaths: 12, assists: 5, score: 4500, modified_matches: 0 },
      swat: { matches: 1, wins: 1, kills: 20, deaths: 4, assists: 2, score: 2000, modified_matches: 1 }
    },
    custom_social: { matches: 2, wins: 1, kills: 30, deaths: 10, assists: 4, score: 3000, modified_matches: 2 },
    challenges: { day_id: 20500, week_id: 2928, total_completed: 5, daily: [{ id: 0, cat: 0, title: "Pillar to Post", progress: 50, target: 50, xp: 2500, done: 1 }], weekly: [] },
    recent_matches: [{ mode: "Custom", map: "bloodgulch", won: 1, kills: 20, deaths: 5, assists: 3, score: 2000, ts: 1700000000, gametype: "slayer", modified: 1, variant_name: "Sticky Fiesta", mod_tags: "Inf Nades,Custom Loadout" }]
  };

  const s1 = await makeSignedRequest("/api/stats", payload1, p1, k1);
  const res1 = await statsApi.onRequestPost({
    request: new Request("https://halostats.cc/api/stats", { method: "POST", headers: s1.headers, body: s1.rawBody }),
    env
  });
  assert.equal(res1.status, 200);
  const j1 = await res1.json();
  assert.equal(j1.ok, true);
  assert.equal(j1.trust_tier, "verified");

  // Server must recompute achievement_score = 20 (NOT 9999)
  const stored1 = JSON.parse(DB.tables.spartan_profiles.get(p1).payload_json);
  assert.equal(stored1.achievement_score, 20);
  assert.equal(stored1.gametypes.swat.wins, 1);
  assert.equal(stored1.custom_social.matches, 2);
  assert.equal(stored1.challenges.total_completed, 5);
  assert.equal(stored1.recent_matches[0].mod_tags, "Inf Nades,Custom Loadout");

  // Tampered body with old signature -> 401
  const resTamper = await statsApi.onRequestPost({
    request: new Request("https://halostats.cc/api/stats", {
      method: "POST",
      headers: s1.headers,
      body: JSON.stringify({ ...payload1, career_xp: 9999999 })
    }),
    env
  });
  assert.equal(resTamper.status, 401);

  // Stale timestamp (>300s) -> 401
  const sStale = await makeSignedRequest("/api/stats", payload1, p1, k1, undefined, security.nowSec() - 400);
  const resStale = await statsApi.onRequestPost({
    request: new Request("https://halostats.cc/api/stats", { method: "POST", headers: sStale.headers, body: sStale.rawBody }),
    env
  });
  assert.equal(resStale.status, 401);

  // Downgrade attempt (enrolled profile dropping X-Faber-* headers) -> 401
  const resDowngrade = await statsApi.onRequestPost({
    request: new Request("https://halostats.cc/api/stats", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(payload1)
    }),
    env
  });
  assert.equal(resDowngrade.status, 401);
}

// 2. Test Legacy client still allowed for un-enrolled player_id & Plausibility Flagging
{
  const legId = "LEGACY9999888877";
  const rLeg1 = await statsApi.onRequestPost({
    request: new Request("https://halostats.cc/api/stats", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({
        player_id: legId,
        gamertag: "OldBuild",
        career_xp: 1000,
        career: { total_matches: 2, total_kills: 20, total_deaths: 10, ranked_matches: 1, ranked_wins: 0, ranked_losses: 1 }
      })
    }),
    env
  });
  assert.equal(rLeg1.status, 200);
  const jLeg1 = await rLeg1.json();
  assert.equal(jLeg1.trust_tier, "legacy");

  // Massive impossible jump < 60s later -> flagged!
  const rLegFlag = await statsApi.onRequestPost({
    request: new Request("https://halostats.cc/api/stats", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({
        player_id: legId,
        gamertag: "OldBuild",
        career_xp: 900000,
        career: { total_matches: 3, total_kills: 5000, total_deaths: 10, ranked_matches: 1, ranked_wins: 5, ranked_losses: 0 }
      })
    }),
    env
  });
  assert.equal(rLegFlag.status, 200);
  const jFlag = await rLegFlag.json();
  assert.equal(jFlag.trust_tier, "flagged");
}

// 3. Test 2-Peer Ranked Match Attestation promotion to "attested"
{
  const pA = "ATTESTA000000001", kA = "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA";
  const pB = "ATTESTB000000002", kB = "BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB";
  const mid = "rnk_1234abcd_99887766";

  const bodyA = {
    device_id: pA,
    gamertag: "Alpha",
    career: { total_matches: 1, total_kills: 15, ranked_matches: 1, ranked_wins: 1, ranked_losses: 0, ranked_points: 2 },
    match_attestation: { match_id: mid, map: "bloodgulch", player_count: 2, won: 1, kills: 15, deaths: 5, score: 1500, is_host: 1 }
  };
  const bodyB = {
    device_id: pB,
    gamertag: "Bravo",
    career: { total_matches: 1, total_kills: 5, ranked_matches: 1, ranked_wins: 0, ranked_losses: 1, ranked_points: 0 },
    match_attestation: { match_id: mid, map: "bloodgulch", player_count: 2, won: 0, kills: 5, deaths: 15, score: 500, is_host: 0 }
  };

  const sA = await makeSignedRequest("/api/stats", bodyA, pA, kA);
  const rA = await statsApi.onRequestPost({
    request: new Request("https://halostats.cc/api/stats", { method: "POST", headers: sA.headers, body: sA.rawBody }),
    env
  });
  assert.equal((await rA.json()).trust_tier, "verified"); // only 1 peer so far

  const sB = await makeSignedRequest("/api/stats", bodyB, pB, kB);
  const rB = await statsApi.onRequestPost({
    request: new Request("https://halostats.cc/api/stats", { method: "POST", headers: sB.headers, body: sB.rawBody }),
    env
  });
  assert.equal((await rB.json()).trust_tier, "attested"); // promoted!
  assert.equal(JSON.parse(DB.tables.spartan_profiles.get(pA).payload_json).trust_tier, "attested");
}

// 4. Test PBKDF2 Register + Legacy SHA-256 Login Upgrade + Passwordless 6-Digit login_with_code + Hardened link_device + update_profile social_presence sync
{
  // Passwordless login_with_code using the 6-digit code emitted for p1 ("482910")
  const rCodeLogin = await statsApi.onRequestPost({
    request: new Request("https://halostats.cc/api/stats", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ action: "login_with_code", code: "482910", profile_name: "SpartanChief117" })
    }),
    env
  });
  assert.equal(rCodeLogin.status, 200);
  const jCode = await rCodeLogin.json();
  assert.equal(jCode.ok, true);
  assert.equal(jCode.device_id, "DEADBEEF00001111");
  assert.ok(jCode.token && jCode.token.length >= 20);
  const webToken = jCode.token;

  // Same code cannot be reused
  const rReuse = await statsApi.onRequestPost({
    request: new Request("https://halostats.cc/api/stats", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ action: "login_with_code", code: "482910" })
    }),
    env
  });
  assert.equal(rReuse.status, 400);

  // Hardened link_device MUST reject direct device_payload without valid 6-digit code
  const rBypass = await statsApi.onRequestPost({
    request: new Request("https://halostats.cc/api/stats", {
      method: "POST",
      headers: { "Content-Type": "application/json", Authorization: `Bearer ${webToken}` },
      body: JSON.stringify({
        action: "link_device",
        token: webToken,
        code: "000000",
        device_payload: { player_id: "SPOOFED123456789" }
      })
    }),
    env
  });
  assert.equal(rBypass.status, 400);

  // Register PBKDF2 account
  const rReg = await statsApi.onRequestPost({
    request: new Request("https://halostats.cc/api/stats", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ action: "register", username: "arbiter01", profile_name: "Arbiter", password: "wortwortwort" })
    }),
    env
  });
  assert.equal(rReg.status, 200);
  let arbRow = null;
  for (const u of DB.tables.user_accounts.values()) {
    if (u.username === "arbiter01") arbRow = u;
  }
  assert.ok(arbRow.password_hash.startsWith("pbkdf2_sha256$100000$"));

  // Legacy SHA-256 hash transparently upgrades to PBKDF2 upon login
  const legacyUserId = "USR-LEG001";
  const legHash = await security.sha256Hex("opence_genesis_salt:johnsmith:halo1ce");
  DB.tables.user_accounts.set(legacyUserId, {
    user_id: legacyUserId,
    username: "johnsmith",
    profile_name: "JohnSmith",
    password_hash: legHash,
    session_token: "",
    is_admin: 0,
    created_at: new Date().toISOString()
  });
  const rLegLogin = await statsApi.onRequestPost({
    request: new Request("https://halostats.cc/api/stats", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ action: "login", username: "johnsmith", password: "halo1ce" })
    }),
    env
  });
  assert.equal(rLegLogin.status, 200);
  assert.ok(DB.tables.user_accounts.get(legacyUserId).password_hash.startsWith("pbkdf2_sha256$100000$"));

  // 5. /api/social auth enforcement, heartbeat signature, chat_send w/ Bearer, update_profile sync, integer flags + sender_emblem
  const unauthSocial = await socialApi.onRequestPost({
    request: new Request("https://halostats.cc/api/social", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ action: "chat_send", player_id: "DEADBEEF00001111", body: "spoofed!" })
    }),
    env
  });
  assert.equal(unauthSocial.status, 401);

  // Wrong Bearer token owning another player -> 401
  const arbToken = (await rReg.json()).token;
  const mismatchSocial = await socialApi.onRequestPost({
    request: new Request("https://halostats.cc/api/social", {
      method: "POST",
      headers: { "Content-Type": "application/json", Authorization: `Bearer ${arbToken}` },
      body: JSON.stringify({ action: "chat_send", player_id: "DEADBEEF00001111", body: "impersonate!" })
    }),
    env
  });
  assert.equal(mismatchSocial.status, 401);

  // Valid signed game client heartbeat with nameplate #71
  const hbBody = {
    action: "heartbeat",
    player_id: "DEADBEEF00001111",
    gamertag: "Chief117",
    friend_code: "FBR-1111",
    activity: "In Blood Gulch",
    country_idx: 0,
    emblem: { fg: 2, bg: 4, toggle: 1, c1: 3, c2: 5, c3: 9, nameplate: 71 },
    armor_loadout: { species: 0, spartan_preset: 1, primary_color: 6, secondary_color: 2, visor_color: 4, regions: [1, 0, 0, 0, 0, 0, 0, 0] }
  };
  const sHb = await makeSignedRequest("/api/social", hbBody, "DEADBEEF00001111", "0123456789ABCDEF0123456789ABCDEF");
  const rHb = await socialApi.onRequestPost({
    request: new Request("https://halostats.cc/api/social", { method: "POST", headers: sHb.headers, body: sHb.rawBody }),
    env
  });
  assert.equal(rHb.status, 200);

  // Valid Bearer chat_send from web account linked to DEADBEEF00001111
  const rChat = await socialApi.onRequestPost({
    request: new Request("https://halostats.cc/api/social", {
      method: "POST",
      headers: { "Content-Type": "application/json", Authorization: `Bearer ${webToken}` },
      body: JSON.stringify({ action: "chat_send", player_id: "DEADBEEF00001111", gamertag: "SpartanChief117", channel: 0, country_idx: 0, body: "Hello FaberCE!" })
    }),
    env
  });
  assert.equal(rChat.status, 200);

  // update_profile propagates gamertag to social_presence
  const rUpdProf = await statsApi.onRequestPost({
    request: new Request("https://halostats.cc/api/stats", {
      method: "POST",
      headers: { "Content-Type": "application/json", Authorization: `Bearer ${webToken}` },
      body: JSON.stringify({ action: "update_profile", profile_name: "MasterChiefX" })
    }),
    env
  });
  assert.equal(rUpdProf.status, 200);
  assert.equal(DB.tables.social_presence.get("DEADBEEF00001111").gamertag, "MasterChiefX");

  // GET /api/social poll includes sender_emblem with nameplate 71 & integer online=1
  const rPoll = await socialApi.onRequestGet({
    request: new Request("https://halostats.cc/api/social?action=poll&player_id=DEADBEEF00001111&since=0"),
    env
  });
  const jPoll = await rPoll.json();
  assert.equal(jPoll.ok, true);
  assert.equal(jPoll.messages.length, 1);
  assert.equal(jPoll.messages[0].sender_emblem.nameplate, 71);
  assert.equal(jPoll.online_count, 1);

  // GET /api/stats returns presence map
  const rGetStats = await statsApi.onRequestGet({
    request: new Request("https://halostats.cc/api/stats"),
    env
  });
  const jStats = await rGetStats.json();
  assert.equal(jStats.presence.DEADBEEF00001111.online, 1);
  assert.equal(jStats.presence.DEADBEEF00001111.gamertag, "MasterChiefX");
}

// 6. Verify 96-challenge pool & 4-period non-repeating deck rotation in app.js
{
  const appSrc = fs.readFileSync(path.join(WEB_ROOT, "app.js"), "utf8");
  assert.ok(!appSrc.includes("Math.min(9,"), "Nameplate clamp Math.min(9,) must be removed");
  assert.ok(!appSrc.includes("device_payload:"), "device_payload bypass must be removed from app.js");
  assert.ok(!appSrc.includes("JSON.stringify(localPayload)"), "Loopback re-POST must be removed from app.js");

  // Evaluate pure CHALLENGE_POOL + selectActiveChallengeIndices snippet in isolation
  const poolMatch = appSrc.match(/const CHALLENGE_POOL = \[[\s\S]*?\];/);
  const fnMatch = appSrc.match(/function selectActiveChallengeIndices[\s\S]*?\n\}/);
  assert.ok(poolMatch && fnMatch, "CHALLENGE_POOL and selectActiveChallengeIndices must exist in app.js");
  const checker = new Function(`${poolMatch[0]}\n${fnMatch[0]}\nreturn { CHALLENGE_POOL, selectActiveChallengeIndices };`);
  const { CHALLENGE_POOL, selectActiveChallengeIndices } = checker();

  assert.equal(CHALLENGE_POOL.length, 96);
  for (let cat = 0; cat < 3; cat++) {
    for (let per = 0; per < 2; per++) {
      const seen = new Set();
      for (let slot = 0; slot < 4; slot++) {
        const picked = selectActiveChallengeIndices(cat, per, 400 + slot);
        assert.equal(picked.length, 4);
        for (const id of picked) seen.add(id);
      }
      assert.equal(seen.size, 16, `Category ${cat} Period ${per} did not deal 16 unique challenges across 4 periods`);
    }
  }
}

// 7. v2.19.0 Tests: Ed25519 TOFU + challenge login, public K/D strip vs owner 3-way private_combat, reset_epoch, visibility, delete_profile
{
  const kp = await crypto.subtle.generateKey({ name: "Ed25519" }, true, ["sign", "verify"]);
  const rawPubBytes = new Uint8Array(await crypto.subtle.exportKey("raw", kp.publicKey));
  const edPub = "ed25519:" + Array.from(rawPubBytes, (b) => b.toString(16).padStart(2, "0")).join("");
  const signEdHex = async (msg) => {
    const sig = new Uint8Array(await crypto.subtle.sign({ name: "Ed25519" }, kp.privateKey, new TextEncoder().encode(msg)));
    return Array.from(sig, (b) => b.toString(16).padStart(2, "0")).join("");
  };

  const pidEd = "ED25519TEST00001";
  const secretEd = "FEDCBA9876543210FEDCBA9876543210";
  const bodyEd = {
    device_id: pidEd,
    gamertag: "NobelSix",
    career_xp: 20000,
    career: {
      total_matches: 15,
      total_kills: 210,
      total_deaths: 45,
      total_assists: 24,
      total_score: 45000,
      total_seconds: 5400,
      ff_matches: 7,
      ff_kills: 120,
      ff_deaths: 10,
      ff_assists: 11,
      ff_seconds: 2400,
      mp_matches: 5,
      mp_kills: 60,
      mp_deaths: 22,
      mp_assists: 9,
      mp_score: 6000,
      mp_seconds: 1800,
      ranked_matches: 3,
      ranked_kills: 30,
      ranked_deaths: 13,
      ranked_assists: 4,
      ranked_wins: 2,
      ranked_losses: 1,
      ranked_seconds: 1200,
      reset_epoch: 0
    }
  };
  const sEd = await makeSignedRequest("/api/stats", bodyEd, pidEd, secretEd);
  const tsEd = sEd.headers.get("X-Faber-Ts");
  const bodyHashEd = await security.sha256Hex(sEd.rawBody);
  const canonicalEd = `POST\n/api/stats\n${tsEd}\n${pidEd}\n${bodyHashEd}`;
  sEd.headers.set("X-Faber-PubKey", edPub);
  sEd.headers.set("X-Faber-EdSig", await signEdHex(canonicalEd));

  const rEdSync = await statsApi.onRequestPost({
    request: new Request("https://halostats.cc/api/stats", { method: "POST", headers: sEd.headers, body: sEd.rawBody }),
    env
  });
  assert.equal(rEdSync.status, 200);
  const jEdSync = await rEdSync.json();
  assert.equal(jEdSync.trust_tier, "verified");

  // Reject mismatched Ed25519 public key
  const kpOther = await crypto.subtle.generateKey({ name: "Ed25519" }, true, ["sign", "verify"]);
  const rawOther = new Uint8Array(await crypto.subtle.exportKey("raw", kpOther.publicKey));
  const otherPub = "ed25519:" + Array.from(rawOther, (b) => b.toString(16).padStart(2, "0")).join("");
  const otherSig = new Uint8Array(await crypto.subtle.sign({ name: "Ed25519" }, kpOther.privateKey, new TextEncoder().encode(canonicalEd)));
  const badHdrs = new Headers(sEd.headers);
  badHdrs.set("X-Faber-PubKey", otherPub);
  badHdrs.set("X-Faber-EdSig", Array.from(otherSig, (b) => b.toString(16).padStart(2, "0")).join(""));
  const rMismatch = await statsApi.onRequestPost({
    request: new Request("https://halostats.cc/api/stats", { method: "POST", headers: badHdrs, body: sEd.rawBody }),
    env
  });
  assert.equal(rMismatch.status, 401);

  // Public GET /api/stats MUST strip all K/D & death fields + private_combat
  const rPubGet = await statsApi.onRequestGet({
    request: new Request(`https://halostats.cc/api/stats?player_id=${pidEd}`),
    env
  });
  const jPubGet = await rPubGet.json();
  assert.equal(jPubGet.player.is_owner, false);
  assert.equal(jPubGet.player.private_combat, undefined);
  assert.equal(jPubGet.player.career.total_kills, undefined);
  assert.equal(jPubGet.player.career.total_deaths, undefined);
  assert.equal(jPubGet.player.career.mp_deaths, undefined);
  assert.equal(jPubGet.player.career.ff_deaths, undefined);
  assert.equal(jPubGet.player.career.ranked_deaths, undefined);

  // Passwordless Ed25519 challenge login -> returns Bearer token
  const rChal = await statsApi.onRequestPost({
    request: new Request("https://halostats.cc/api/stats", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ action: "ed25519_challenge", pubkey: edPub })
    }),
    env
  });
  const jChal = await rChal.json();
  assert.equal(jChal.ok, true);
  assert.ok(jChal.challenge.startsWith("halostats-ed25519-login:"));

  const rLogin = await statsApi.onRequestPost({
    request: new Request("https://halostats.cc/api/stats", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({
        action: "ed25519_login",
        nonce: jChal.nonce,
        pubkey: edPub,
        signature: await signEdHex(jChal.challenge)
      })
    }),
    env
  });
  assert.equal(rLogin.status, 200);
  const jLogin = await rLogin.json();
  assert.equal(jLogin.ok, true);
  assert.equal(jLogin.device_id, pidEd);
  const edToken = jLogin.token;

  // Owner GET /api/stats MUST include private_combat 3-way split
  const rOwnGet = await statsApi.onRequestGet({
    request: new Request(`https://halostats.cc/api/stats?player_id=${pidEd}`, {
      headers: { Authorization: `Bearer ${edToken}` }
    }),
    env
  });
  const jOwnGet = await rOwnGet.json();
  assert.equal(jOwnGet.player.is_owner, true);
  assert.equal(jOwnGet.player.private_combat.firefight.kills, 120);
  assert.equal(jOwnGet.player.private_combat.firefight.deaths, 10);
  assert.equal(jOwnGet.player.private_combat.social.kills, 60);
  assert.equal(jOwnGet.player.private_combat.social.deaths, 22);
  assert.equal(jOwnGet.player.private_combat.ranked.kills, 30);
  assert.equal(jOwnGet.player.private_combat.ranked.deaths, 13);

  // Scoped reset ("social") zeroes social MP while preserving Firefight, and increments reset_epoch
  const rReset = await statsApi.onRequestPost({
    request: new Request("https://halostats.cc/api/stats", {
      method: "POST",
      headers: { "Content-Type": "application/json", Authorization: `Bearer ${edToken}` },
      body: JSON.stringify({ action: "reset_stats", player_id: pidEd, scope: "social" })
    }),
    env
  });
  assert.equal(rReset.status, 200);
  const jReset = await rReset.json();
  assert.equal(jReset.reset_epoch, 1);
  assert.equal(jReset.player.private_combat.social.kills, 0);
  assert.equal(jReset.player.private_combat.firefight.kills, 120);

  // Stale telemetry at reset_epoch 0 must be ignored
  const rStaleEpoch = await statsApi.onRequestPost({
    request: new Request("https://halostats.cc/api/stats", { method: "POST", headers: sEd.headers, body: sEd.rawBody }),
    env
  });
  const jStaleEpoch = await rStaleEpoch.json();
  assert.equal(jStaleEpoch.ignored, "stale_reset_epoch");
  assert.equal(jStaleEpoch.reset_epoch, 1);

  // Visibility = private hides from public GET /api/stats and /api/social?action=profile
  const rVis = await statsApi.onRequestPost({
    request: new Request("https://halostats.cc/api/stats", {
      method: "POST",
      headers: { "Content-Type": "application/json", Authorization: `Bearer ${edToken}` },
      body: JSON.stringify({ action: "set_visibility", player_id: pidEd, visibility: "private" })
    }),
    env
  });
  assert.equal((await rVis.json()).visibility, "private");
  const rHiddenGet = await statsApi.onRequestGet({
    request: new Request(`https://halostats.cc/api/stats?player_id=${pidEd}`),
    env
  });
  assert.equal(rHiddenGet.status, 404);
  const rPrivProf = await socialApi.onRequestGet({
    request: new Request(`https://halostats.cc/api/social?action=profile&target_id=${pidEd}`),
    env
  });
  assert.equal((await rPrivProf.json()).profile.private, 1);

  // Owner still sees private profile
  const rOwnHidden = await statsApi.onRequestGet({
    request: new Request(`https://halostats.cc/api/stats?player_id=${pidEd}`, {
      headers: { Authorization: `Bearer ${edToken}` }
    }),
    env
  });
  assert.equal(rOwnHidden.status, 200);

  // Delete profile removes D1 rows cleanly
  const rDel = await statsApi.onRequestPost({
    request: new Request("https://halostats.cc/api/stats", {
      method: "POST",
      headers: { "Content-Type": "application/json", Authorization: `Bearer ${edToken}` },
      body: JSON.stringify({ action: "delete_profile", player_id: pidEd })
    }),
    env
  });
  assert.equal(rDel.status, 200);
  assert.equal(DB.tables.spartan_profiles.get(pidEd), undefined);
  assert.equal(DB.tables.player_signing_keys.get(pidEd), undefined);
}

// 9. Multi-channel chat isolation: GLOBAL (0), CLAN (3), FRIENDS (4)
{
  const pClanA = "CLANA001", keyClanA = "k_clan_a";
  const pClanB = "CLANB002", keyClanB = "k_clan_b";
  const pFrnd  = "FRNDA003", keyFrnd  = "k_frnd_a";

  for (const [id, key, name, clan] of [
    [pClanA, keyClanA, "Alpha", "UNSC"],
    [pClanB, keyClanB, "Bravo", "ODST"],
    [pFrnd, keyFrnd, "FriendOne", ""]
  ]) {
    const reqHb = await makeSignedRequest("/api/social", {
      action: "heartbeat", player_id: id, gamertag: name, clan_tag: clan, country_idx: 0
    }, id, key);
    const resHb = await socialApi.onRequestPost({
      request: new Request("https://halostats.cc/api/social", { method: "POST", headers: reqHb.headers, body: reqHb.rawBody }),
      env
    });
    assert.equal(resHb.status, 200);
  }

  // Friend A <-> FriendOne accepted
  const reqFr = await makeSignedRequest("/api/social", {
    action: "friend_request", player_id: pClanA, gamertag: "Alpha", target: pFrnd
  }, pClanA, keyClanA);
  await socialApi.onRequestPost({
    request: new Request("https://halostats.cc/api/social", { method: "POST", headers: reqFr.headers, body: reqFr.rawBody }),
    env
  });
  const reqAcc = await makeSignedRequest("/api/social", {
    action: "friend_respond", player_id: pFrnd, from_id: pClanA, accept: true
  }, pFrnd, keyFrnd);
  await socialApi.onRequestPost({
    request: new Request("https://halostats.cc/api/social", { method: "POST", headers: reqAcc.headers, body: reqAcc.rawBody }),
    env
  });

  // Alpha sends Clan chat (ch=3, clan=UNSC) & Friends chat (ch=4)
  const sendClan = await makeSignedRequest("/api/social", {
    action: "chat_send", player_id: pClanA, gamertag: "Alpha", channel: 3, clan_tag: "UNSC", body: "Clan UNSC secret"
  }, pClanA, keyClanA);
  assert.equal((await socialApi.onRequestPost({
    request: new Request("https://halostats.cc/api/social", { method: "POST", headers: sendClan.headers, body: sendClan.rawBody }),
    env
  })).status, 200);

  const sendFr = await makeSignedRequest("/api/social", {
    action: "chat_send", player_id: pClanA, gamertag: "Alpha", channel: 4, body: "Friends broadcast"
  }, pClanA, keyClanA);
  assert.equal((await socialApi.onRequestPost({
    request: new Request("https://halostats.cc/api/social", { method: "POST", headers: sendFr.headers, body: sendFr.rawBody }),
    env
  })).status, 200);

  // Bravo (different clan ODST, not a friend of Alpha) must NOT see either message
  const pollB = await socialApi.onRequestGet({
    request: new Request(`https://halostats.cc/api/social?action=poll&player_id=${pClanB}&since=0&clan_tag=ODST`),
    env
  });
  const msgsB = (await pollB.json()).messages.map((m) => m.body);
  assert.equal(msgsB.includes("Clan UNSC secret"), false);
  assert.equal(msgsB.includes("Friends broadcast"), false);

  // FriendOne (friend of Alpha, no clan) MUST see Friends broadcast, MUST NOT see Clan UNSC secret
  const pollF = await socialApi.onRequestGet({
    request: new Request(`https://halostats.cc/api/social?action=poll&player_id=${pFrnd}&since=0`),
    env
  });
  const msgsF = (await pollF.json()).messages.map((m) => m.body);
  assert.equal(msgsF.includes("Friends broadcast"), true);
  assert.equal(msgsF.includes("Clan UNSC secret"), false);

  // Alpha MUST see both
  const pollA = await socialApi.onRequestGet({
    request: new Request(`https://halostats.cc/api/social?action=poll&player_id=${pClanA}&since=0&clan_tag=UNSC`),
    env
  });
  const msgsA = (await pollA.json()).messages.map((m) => m.body);
  assert.equal(msgsA.includes("Clan UNSC secret"), true);
  assert.equal(msgsA.includes("Friends broadcast"), true);
}

// 10. Global Online Players Board & Online / Away / Appear Offline presence status
{
  const pOn = "PRESON01", kOn = "k_pres_on";
  const pAw = "PRESAW02", kAw = "k_pres_aw";
  const pOf = "PRESOF03", kOf = "k_pres_of";

  for (const [id, key, name, st, act, jaddr] of [
    [pOn, kOn, "ActiveSpartan", "online", "Multiplayer Lobby (1/16)", "1.2.3.4:2302"],
    [pAw, kAw, "AwayElite", "away", "Away - Main Menu", ""],
    [pOf, kOf, "GhostNinja", "offline", "Main Menu", "5.6.7.8:2302"]
  ]) {
    const reqHb = await makeSignedRequest("/api/social", {
      action: "heartbeat", player_id: id, gamertag: name, status: st,
      activity: act, join_address: jaddr, players_cur: 1, players_max: 16
    }, id, key);
    const resHb = await socialApi.onRequestPost({
      request: new Request("https://halostats.cc/api/social", { method: "POST", headers: reqHb.headers, body: reqHb.rawBody }),
      env
    });
    assert.equal(resHb.status, 200);
  }

  const pollOn = await socialApi.onRequestGet({
    request: new Request(`https://halostats.cc/api/social?action=poll&player_id=${pOn}&since=0`),
    env
  });
  const jPoll = await pollOn.json();
  assert.equal(Array.isArray(jPoll.online_players), true);
  const byId = new Map(jPoll.online_players.map((p) => [p.player_id, p]));
  assert.equal(byId.get(pOn).status, "online");
  assert.equal(byId.get(pOn).status_code, 1);
  assert.equal(byId.get(pOn).joinable, 1);
  assert.equal(byId.get(pAw).status, "away");
  assert.equal(byId.get(pAw).status_code, 2);
  assert.equal(byId.get(pAw).joinable, 0);
  assert.equal(byId.has(pOf), false);
  assert.equal(jPoll.online_count, jPoll.online_players.length);

  const profOff = await socialApi.onRequestGet({
    request: new Request(`https://halostats.cc/api/social?action=profile&target_id=${pOf}`),
    env
  });
  const jOff = await profOff.json();
  assert.equal(jOff.profile.online, 0);
  assert.equal(jOff.profile.status, "offline");

  const statsRes = await statsApi.onRequestGet({
    request: new Request("https://halostats.cc/api/stats"),
    env
  });
  assert.equal(statsRes.status, 200);
  const jStats = await statsRes.json();
  assert.equal(jStats.presence[pOn].online, 1);
  assert.equal(jStats.presence[pOn].status, "online");
  assert.equal(jStats.presence[pAw].online, 1);
  assert.equal(jStats.presence[pAw].status, "away");
  assert.equal(jStats.presence[pOf].online, 0);
  assert.equal(jStats.presence[pOf].status, "offline");
}

console.log("ALL HALOSTATS-WEB v2.22.0 SECURITY, ED25519, PRIVACY, SOCIAL, ONLINE BOARD & PRESENCE TESTS PASSED!");
