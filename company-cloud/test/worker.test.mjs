import { test } from "node:test";
import assert from "node:assert/strict";
import { DatabaseSync } from "node:sqlite";
import { readFileSync } from "node:fs";
import { generateKeyPairSync } from "node:crypto";
import worker from "../src/worker.mjs";

function setup() {
  const db = new DatabaseSync(":memory:");
  db.exec(
    readFileSync(
      new URL("../migrations/0001_company.sql", import.meta.url),
      "utf8",
    ),
  );
  db.exec(
    readFileSync(
      new URL("../migrations/0002_viewer.sql", import.meta.url),
      "utf8",
    ),
  );
  db.exec(
    readFileSync(
      new URL("../migrations/0003_company_sessions.sql", import.meta.url),
      "utf8",
    ),
  );
  const adapter = {
    prepare(sql) {
      let args = [];
      return {
        bind(...values) {
          args = values;
          return this;
        },
        async first() {
          return db.prepare(sql).get(...args) || null;
        },
        async all() {
          return { results: db.prepare(sql).all(...args) };
        },
        async run() {
          return db.prepare(sql).run(...args);
        },
      };
    },
    async batch(statements) {
      db.exec("BEGIN");
      try {
        const results = [];
        for (const statement of statements) results.push(await statement.run());
        db.exec("COMMIT");
        return results;
      } catch (error) {
        db.exec("ROLLBACK");
        throw error;
      }
    },
  };
  const env = {
    DB: adapter,
    COMPANY_ADMIN_TOKEN: "a".repeat(40),
    SESSION_SECRET: "b".repeat(40),
    ASSETS: { fetch: async () => new Response("asset") },
  };
  let cookie;
  async function call(path, method = "GET", data, extra = {}) {
    const headers = {
      ...(method === "GET" ? {} : { Origin: "https://test.workers.dev" }),
      ...(cookie ? { Cookie: cookie } : {}),
      ...extra,
    };
    return worker.fetch(
      new Request(`https://test.workers.dev${path}`, {
        method,
        headers,
        body: data === undefined ? undefined : JSON.stringify(data),
      }),
      env,
    );
  }
  async function login() {
    const response = await call("/api/company/login", "POST", {
      token: env.COMPANY_ADMIN_TOKEN,
    });
    assert.equal(response.status, 200);
    cookie = response.headers.get("Set-Cookie").split(";")[0];
    return response;
  }
  async function enroll(name = "Site") {
    const customer = await (
      await call("/api/company/customers", "POST", { name: "BIO EGYPT" })
    ).json();
    return (
      await call("/api/company/sites", "POST", {
        name,
        customerId: customer.id,
      })
    ).json();
  }
  return {
    db,
    env,
    call,
    login,
    enroll,
    getCookie: () => cookie,
    setCookie: (value) => (cookie = value),
  };
}
const pair = generateKeyPairSync("rsa", { modulusLength: 2048 });
const publicKey = pair.publicKey.export({ format: "jwk" });
const heartbeat = {
  publicKey,
  status: "UP",
  version: "0.20.1",
  uptime: 1,
  remoteControl: true,
};
const auth = (site) => ({ Authorization: `Bearer ${site.token}` });
test("company session protects customer data, requires same origin, and is HttpOnly", async () => {
  const s = setup();
  assert.equal((await s.call("/api/company/overview")).status, 401);
  assert.equal(
    (
      await s.call(
        "/api/company/login",
        "POST",
        { token: s.env.COMPANY_ADMIN_TOKEN },
        { Origin: "https://evil.example" },
      )
    ).status,
    403,
  );
  const response = await s.login();
  assert.match(
    response.headers.get("Set-Cookie"),
    /Secure; HttpOnly; SameSite=Strict/,
  );
  assert.equal(
    (
      await s.call(
        "/api/company/customers",
        "POST",
        { name: "Test" },
        { Origin: "https://evil.example" },
      )
    ).status,
    403,
  );
  s.setCookie(s.getCookie() + "tampered");
  assert.equal((await s.call("/api/company/overview")).status, 401);
});
test("login is rate limited and short/unconfigured secrets fail closed", async () => {
  const s = setup();
  for (let i = 0; i < 10; i++)
    assert.equal(
      (await s.call("/api/company/login", "POST", { token: "wrong" })).status,
      401,
    );
  assert.equal(
    (
      await s.call("/api/company/login", "POST", {
        token: s.env.COMPANY_ADMIN_TOKEN,
      })
    ).status,
    429,
  );
  s.env.SESSION_SECRET = "short";
  assert.equal(
    (
      await s.call("/api/company/login", "POST", {
        token: s.env.COMPANY_ADMIN_TOKEN,
      })
    ).status,
    503,
  );
});
test("enrollment token is one-time output, hashed in DB, and absent from overview", async () => {
  const s = setup();
  await s.login();
  const site = await s.enroll();
  assert.ok(site.token);
  const row = s.db.prepare("SELECT * FROM sites").get();
  assert.notEqual(row.agent_hash, site.token);
  const overview = await (await s.call("/api/company/overview")).json();
  assert.equal(overview.sites[0].connection, "pending");
  assert.equal(overview.licenseEnforcement, false);
  assert.ok(!JSON.stringify(overview).includes(site.token));
  assert.equal(overview.sites[0].agent_hash, undefined);
});
test("site authentication, enrollment public key pinning and last-seen transitions", async () => {
  const s = setup();
  await s.login();
  const site = await s.enroll();
  assert.equal(
    (
      await s.call(`/api/agent/${site.id}/heartbeat`, "POST", heartbeat, {
        Authorization: "Bearer wrong",
      })
    ).status,
    401,
  );
  assert.equal(
    (
      await s.call(
        `/api/agent/${site.id}/heartbeat`,
        "POST",
        heartbeat,
        auth(site),
      )
    ).status,
    200,
  );
  let overview = await (await s.call("/api/company/overview")).json();
  assert.equal(overview.sites[0].connection, "online");
  const storedHeartbeat = s.db.prepare("SELECT heartbeat FROM sites WHERE id=?").get(site.id);
  assert.equal(JSON.parse(storedHeartbeat.heartbeat).version, "0.20.1");
  const next = generateKeyPairSync("rsa", {
    modulusLength: 2048,
  }).publicKey.export({ format: "jwk" });
  assert.equal(
    (
      await s.call(
        `/api/agent/${site.id}/heartbeat`,
        "POST",
        { ...heartbeat, publicKey: next },
        auth(site),
      )
    ).status,
    409,
  );
  s.db.prepare("UPDATE sites SET last_seen=?").run(Date.now() - 200_000);
  overview = await (await s.call("/api/company/overview")).json();
  assert.equal(overview.sites[0].connection, "offline");
});
test("site licenses validate limits, expire, renew and remain monitor-only", async () => {
  const s = setup();
  await s.login();
  const site = await s.enroll();
  const data = {
    siteId: site.id,
    startsAt: Date.now() - 20000,
    expiresAt: Date.now() - 1000,
    sensorLimit: 20,
    deviceLimit: 4,
    status: "trial",
  };
  assert.equal(
    (await s.call("/api/company/licenses", "POST", { ...data, sensorLimit: 0 }))
      .status,
    400,
  );
  const license = await (
    await s.call("/api/company/licenses", "POST", data)
  ).json();
  let overview = await (await s.call("/api/company/overview")).json();
  assert.equal(overview.licenses[0].effective_status, "expired");
  assert.equal(
    (
      await s.call(`/api/company/licenses/${license.id}`, "PATCH", {
        ...data,
        expiresAt: Date.now() + 100000,
        status: "active",
      })
    ).status,
    200,
  );
  overview = await (await s.call("/api/company/overview")).json();
  assert.equal(overview.licenses[0].effective_status, "active");
  assert.equal(overview.licenseEnforcement, false);
});
test("remote commands require online opted-in site and cannot be claimed/completed by another site", async () => {
  const s = setup();
  await s.login();
  const a = await s.enroll("A"),
    b = await s.enroll("B");
  const id = crypto.randomUUID(),
    envelope = { key: "wrapped", iv: "iv", ciphertext: "encrypted" };
  assert.equal(
    (
      await s.call(`/api/company/sites/${a.id}/commands`, "POST", {
        id,
        envelope,
      })
    ).status,
    409,
  );
  await s.call(`/api/agent/${a.id}/heartbeat`, "POST", heartbeat, auth(a));
  assert.equal(
    (
      await s.call(`/api/company/sites/${a.id}/commands`, "POST", {
        id,
        envelope,
      })
    ).status,
    202,
  );
  const wrong = await (
    await s.call(`/api/agent/${b.id}/claim`, "POST", {}, auth(b))
  ).json();
  assert.equal(wrong.job, null);
  const claim = await (
    await s.call(`/api/agent/${a.id}/claim`, "POST", {}, auth(a))
  ).json();
  assert.equal(claim.job.id, id);
  const again = await (
    await s.call(`/api/agent/${a.id}/claim`, "POST", {}, auth(a))
  ).json();
  assert.equal(again.job, null);
  const result = { iv: "iv", ciphertext: "encrypted result" };
  assert.equal(
    (await s.call(`/api/agent/${b.id}/result`, "POST", { id, result }, auth(b)))
      .status,
    409,
  );
  assert.equal(
    (await s.call(`/api/agent/${a.id}/result`, "POST", { id, result }, auth(a)))
      .status,
    200,
  );
  assert.equal(
    (await s.call(`/api/agent/${a.id}/result`, "POST", { id, result }, auth(a)))
      .status,
    409,
  );
  assert.equal(
    (await s.call(`/api/company/sites/${b.id}/commands/${id}`)).status,
    404,
  );
  const read = await (
    await s.call(`/api/company/sites/${a.id}/commands/${id}`)
  ).json();
  assert.equal(read.state, "completed");
  assert.deepEqual(read.result, result);
});
test("revoking site blocks agent and expires pending commands", async () => {
  const s = setup();
  await s.login();
  const site = await s.enroll();
  await s.call(
    `/api/agent/${site.id}/heartbeat`,
    "POST",
    heartbeat,
    auth(site),
  );
  const id = crypto.randomUUID();
  await s.call(`/api/company/sites/${site.id}/commands`, "POST", {
    id,
    envelope: { key: "x", iv: "x", ciphertext: "x" },
  });
  assert.equal(
    (await s.call(`/api/company/sites/${site.id}/revoke`, "POST", {})).status,
    200,
  );
  assert.equal(
    (await s.call(`/api/agent/${site.id}/claim`, "POST", {}, auth(site)))
      .status,
    401,
  );
  assert.equal(s.db.prepare("SELECT state FROM jobs").get().state, "expired");
});
test("expired jobs are never claimed; scheduled cleanup erases encrypted payloads", async () => {
  const s = setup();
  await s.login();
  const site = await s.enroll();
  await s.call(
    `/api/agent/${site.id}/heartbeat`,
    "POST",
    heartbeat,
    auth(site),
  );
  await s.call(`/api/company/sites/${site.id}/commands`, "POST", {
    id: crypto.randomUUID(),
    envelope: { key: "x", iv: "x", ciphertext: "x" },
  });
  s.db.prepare("UPDATE jobs SET expires_at=?").run(Date.now() - 1);
  const claim = await (
    await s.call(`/api/agent/${site.id}/claim`, "POST", {}, auth(site))
  ).json();
  assert.equal(claim.job, null);
  await worker.scheduled({}, s.env);
  const row = s.db.prepare("SELECT * FROM jobs").get();
  assert.equal(row.state, "expired");
  assert.equal(row.envelope, "");
});
test("body limits and security headers apply to error and asset responses", async () => {
  const s = setup();
  await s.login();
  assert.equal(
    (
      await s.call("/api/company/customers", "POST", {
        name: "x".repeat(600001),
      })
    ).status,
    413,
  );
  const response = await s.call("/");
  assert.equal(response.headers.get("X-Frame-Options"), "DENY");
  assert.match(
    response.headers.get("Content-Security-Policy"),
    /connect-src 'self'/,
  );
});

test("owner routes serve canonical HTML without redirecting the browser away from owner login", async () => {
  const s = setup();
  await s.login();
  s.env.ASSETS.fetch = async (request) => {
    const url = new URL(request.url);
    if (url.pathname === "/owner.html")
      return Response.redirect(new URL("/owner", url), 307);
    if (url.pathname === "/owner")
      return new Response("<html>Owner application</html>", {
        headers: { "Content-Type": "text/html" },
      });
    return new Response("Not found", { status: 404 });
  };
  for (const path of [
    "/system-owner/login",
    "/system-owner",
    "/system-owner/installations",
  ]) {
    const response = await s.call(path);
    assert.equal(response.status, 200);
    assert.equal(response.headers.get("Location"), null);
    assert.match(await response.text(), /Owner application/);
  }
  s.setCookie(undefined);
  assert.equal((await s.call("/system-owner/login")).status, 401);
});

test("heartbeat synchronizes only the authenticated site's pilot licenses including renewals", async () => {
  const s = setup();
  await s.login();
  const a = await s.enroll("A");
  const b = await s.enroll("B");
  s.db
    .prepare("INSERT INTO licenses VALUES (?,?,?,?,?,?,?,?)")
    .run("lic-a", a.id, 1, 100, 7, 1, "trial", 1);
  s.db
    .prepare("INSERT INTO licenses VALUES (?,?,?,?,?,?,?,?)")
    .run("lic-b", b.id, 1, 100, 20, 2, "active", 1);
  const poll = async () =>
    (
      await s.call(`/api/agent/${a.id}/heartbeat`, "POST", heartbeat, {
        Authorization: `Bearer ${a.token}`,
      })
    ).json();
  let result = await poll();
  assert.equal(result.licenseSnapshot.enforcement, false);
  assert.equal(result.licenseSnapshot.siteId, a.id);
  assert.deepEqual(
    result.licenseSnapshot.licenses.map((x) => x.id),
    ["lic-a"],
  );
  s.db.prepare("UPDATE licenses SET expires_at=200 WHERE id='lic-a'").run();
  result = await poll();
  assert.equal(result.licenseSnapshot.licenses[0].expires_at, 200);
  s.db.prepare("DELETE FROM licenses WHERE id='lic-a'").run();
  result = await poll();
  assert.deepEqual(result.licenseSnapshot.licenses, []);
});

test("company removal requires auth and same origin, isolates other sites and clears dependent records", async () => {
  const s = setup();
  await s.login();
  const a = await s.enroll("A"),
    b = await s.enroll("B");
  s.db
    .prepare("INSERT INTO licenses VALUES (?,?,?,?,?,?,?,?)")
    .run("remove-me", a.id, 1, 200, 7, 1, "trial", 1);
  s.db
    .prepare("INSERT INTO licenses VALUES (?,?,?,?,?,?,?,?)")
    .run("keep-me", b.id, 1, 200, 7, 1, "trial", 1);
  const cookie = s.getCookie();
  s.setCookie(undefined);
  assert.equal(
    (await s.call("/api/company/licenses/remove-me", "DELETE")).status,
    401,
  );
  s.setCookie(cookie);
  assert.equal(
    (
      await s.call("/api/company/licenses/remove-me", "DELETE", undefined, {
        Origin: "https://evil.invalid",
      })
    ).status,
    403,
  );
  assert.equal(
    (await s.call("/api/company/licenses/remove-me", "DELETE")).status,
    200,
  );
  assert.equal(
    s.db.prepare("SELECT count(*) AS n FROM licenses WHERE site_id=?").get(a.id)
      .n,
    0,
  );
  assert.ok(s.db.prepare("SELECT * FROM sites WHERE id=?").get(a.id));
  s.db
    .prepare("INSERT INTO licenses VALUES (?,?,?,?,?,?,?,?)")
    .run("site-license", a.id, 1, 200, 7, 1, "trial", 1);
  s.db
    .prepare("INSERT INTO jobs VALUES (?,?,?,?,?,?,?)")
    .run("job-a", a.id, "encrypted", null, "queued", 1, Date.now() + 60000);
  assert.equal(
    (await s.call(`/api/company/sites/${a.id}`, "DELETE")).status,
    200,
  );
  assert.equal(
    (await s.call(`/api/agent/${a.id}/heartbeat`, "POST", heartbeat, auth(a)))
      .status,
    401,
  );
  assert.equal(
    s.db.prepare("SELECT count(*) AS n FROM jobs WHERE site_id=?").get(a.id).n,
    0,
  );
  assert.equal(
    s.db.prepare("SELECT count(*) AS n FROM licenses WHERE site_id=?").get(a.id)
      .n,
    0,
  );
  assert.ok(s.db.prepare("SELECT * FROM licenses WHERE id='keep-me'").get());
  assert.ok(s.db.prepare("SELECT * FROM sites WHERE id=?").get(b.id));
  assert.equal(
    s.db
      .prepare(
        "SELECT count(*) AS n FROM audit WHERE action IN ('site.deleted','license.deleted')",
      )
      .get().n,
    2,
  );
  assert.equal(
    (await s.call(`/api/company/sites/${a.id}`, "DELETE")).status,
    404,
  );
});

test("viewer session isolates customers and company access, then revokes immediately", async () => {
  const s = setup();
  await s.login();
  const a = await s.enroll("A"),
    b = await s.enroll("B");
  const customer = s.db
    .prepare("SELECT customer_id FROM sites WHERE id=?")
    .get(a.id).customer_id;
  const create = await s.call("/api/company/viewers", "POST", {
    customerId: customer,
    name: "Site viewer",
    username: "viewer-a",
    password: "customer-password-123",
  });
  assert.equal(create.status, 201);
  const { id } = await create.json();
  assert.ok(
    !s.db
      .prepare("SELECT password_hash FROM viewer_users")
      .get()
      .password_hash.includes("customer-password-123"),
  );
  const companyCookie = s.getCookie();
  assert.equal((await s.call("/api/viewer/overview")).status, 401);
  const login = await s.call("/api/viewer/login", "POST", {
    username: "viewer-a",
    password: "customer-password-123",
  });
  assert.equal(login.status, 200);
  const viewerCookie = login.headers.get("Set-Cookie").split(";")[0];
  assert.match(
    login.headers.get("Set-Cookie"),
    /Secure; HttpOnly; SameSite=Strict/,
  );
  s.setCookie(viewerCookie);
  assert.equal((await s.call("/api/company/overview")).status, 401);
  const overview = await (await s.call("/api/viewer/overview")).json();
  assert.equal(overview.role, "VIEWER");
  assert.deepEqual(
    overview.sites.map((s) => s.id),
    [a.id],
  );
  assert.ok(!JSON.stringify(overview).includes(b.id));
  assert.equal((await s.call("/api/viewer/overview", "POST", {})).status, 405);
  assert.equal(
    (await s.call("/api/company/customers", "POST", { name: "Forbidden" }))
      .status,
    401,
  );
  assert.equal(
    (
      await s.call(
        "/api/viewer/logout",
        "POST",
        {},
        { Origin: "https://evil.example" },
      )
    ).status,
    403,
  );
  s.setCookie(companyCookie);
  assert.equal(
    (await s.call(`/api/company/viewers/${id}`, "PATCH", { disabled: true }))
      .status,
    200,
  );
  s.setCookie(viewerCookie);
  assert.equal((await s.call("/api/viewer/overview")).status, 401);
});
const snapshot = () => ({
  schemaVersion: 1,
  capturedAt: new Date().toISOString(),
  telemetryAvailable: true,
  rooms: [{ id: "1", name: "Cold room", code: "CR1" }],
  sensors: [
    {
      id: "1",
      roomId: "1",
      name: "Temperature",
      code: "T1",
      type: "temperature",
      unit: "°C",
      value: 4.5,
      recordedAt: new Date().toISOString(),
    },
  ],
  alarms: [
    {
      id: "installation:1",
      sensorId: "1",
      roomId: "1",
      type: "CRITICAL_HIGH",
      severity: "CRITICAL",
      status: "TRIGGERED",
      value: 10,
      triggeredAt: new Date().toISOString(),
      recoveredAt: null,
    },
  ],
});
test("agent snapshots validate data, authenticate site and respect revocation", async () => {
  const s = setup();
  await s.login();
  const a = await s.enroll("A"),
    b = await s.enroll("B"),
    data = snapshot();
  assert.equal(
    (await s.call(`/api/agent/${a.id}/snapshot`, "POST", data)).status,
    401,
  );
  assert.equal(
    (
      await s.call(
        `/api/agent/${a.id}/snapshot`,
        "POST",
        { ...data, sensors: [{ ...data.sensors[0], roomId: "unknown" }] },
        auth(a),
      )
    ).status,
    400,
  );
  assert.equal(
    (
      await s.call(
        `/api/agent/${a.id}/snapshot`,
        "POST",
        { ...data, capturedAt: "2020-01-01T00:00:00Z" },
        auth(a),
      )
    ).status,
    400,
  );
  assert.equal(
    (await s.call(`/api/agent/${a.id}/snapshot`, "POST", data, auth(a))).status,
    200,
  );
  assert.ok(
    s.db.prepare("SELECT * FROM viewer_snapshots WHERE site_id=?").get(a.id),
  );
  assert.equal(
    s.db.prepare("SELECT * FROM viewer_snapshots WHERE site_id=?").get(b.id),
    undefined,
  );
  assert.equal(
    (await s.call(`/api/agent/${b.id}/snapshot`, "POST", data, auth(a))).status,
    401,
  );
  await s.call(`/api/company/sites/${a.id}/revoke`, "POST", {});
  assert.equal(
    (await s.call(`/api/agent/${a.id}/snapshot`, "POST", data, auth(a))).status,
    401,
  );
  assert.equal(
    (await s.call(`/api/company/sites/${a.id}`, "DELETE")).status,
    200,
  );
  assert.equal(
    s.db.prepare("SELECT count(*) AS n FROM viewer_snapshots").get().n,
    0,
  );
});
test("password changes invalidate sessions; viewer login is rate limited", async () => {
  const s = setup();
  await s.login();
  const a = await s.enroll();
  const customer = s.db
    .prepare("SELECT customer_id FROM sites WHERE id=?")
    .get(a.id).customer_id;
  const { id } = await (
    await s.call("/api/company/viewers", "POST", {
      customerId: customer,
      name: "Viewer",
      username: "view1",
      password: "old-password-123",
    })
  ).json();
  const companyCookie = s.getCookie(),
    login = await s.call("/api/viewer/login", "POST", {
      username: "view1",
      password: "old-password-123",
    });
  const viewerCookie = login.headers.get("Set-Cookie").split(";")[0];
  await s.call(`/api/company/viewers/${id}`, "PATCH", {
    disabled: false,
    password: "new-password-456",
  });
  s.setCookie(viewerCookie);
  assert.equal((await s.call("/api/viewer/overview")).status, 401);
  s.setCookie(companyCookie);
  assert.equal(
    (
      await s.call("/api/viewer/login", "POST", {
        username: "view1",
        password: "old-password-123",
      })
    ).status,
    401,
  );
  assert.equal(
    (
      await s.call("/api/viewer/login", "POST", {
        username: "view1",
        password: "new-password-456",
      })
    ).status,
    200,
  );
  for (let i = 0; i < 7; i++)
    await s.call("/api/viewer/login", "POST", {
      username: "view1",
      password: "wrong-password-123",
    });
  assert.equal(
    (
      await s.call("/api/viewer/login", "POST", {
        username: "view1",
        password: "new-password-456",
      })
    ).status,
    429,
  );
});

test("push queue is customer-scoped, deduplicated, retries failures and removes expired subscriptions", async () => {
  const { createECDH, randomBytes } = await import("node:crypto");
  const { default: webpush } = await import("web-push");
  const { deliverPush } = await import("../src/viewer.mjs");
  const s = setup();
  await s.login();
  const a = await s.enroll("A"),
    b = await s.enroll("B");
  const ac = s.db
    .prepare("SELECT customer_id FROM sites WHERE id=?")
    .get(a.id).customer_id;
  const bc = s.db
    .prepare("SELECT customer_id FROM sites WHERE id=?")
    .get(b.id).customer_id;
  for (const [id, customer] of [
    ["ua", ac],
    ["ub", bc],
  ])
    s.db
      .prepare("INSERT INTO viewer_users VALUES (?,?,?,?,?,0,?)")
      .run(id, customer, id, id, "unused", Date.now());
  const key = createECDH("prime256v1");
  key.generateKeys();
  const subscription = {
    endpoint: "https://fcm.googleapis.com/test",
    keys: {
      p256dh: key.getPublicKey().toString("base64url"),
      auth: randomBytes(16).toString("base64url"),
    },
  };
  for (const [id, user] of [
    ["pa", "ua"],
    ["pb", "ub"],
  ])
    s.db.prepare("INSERT INTO viewer_subscriptions VALUES (?,?,?,?,?)").run(
      id,
      user,
      subscription.endpoint + id,
      JSON.stringify({
        ...subscription,
        endpoint: subscription.endpoint + id,
      }),
      Date.now() - 1000,
    );
  Object.assign(s.env, webpush.generateVAPIDKeys());
  s.env.VAPID_PUBLIC_KEY = s.env.publicKey;
  s.env.VAPID_PRIVATE_KEY = s.env.privateKey;
  s.env.VAPID_SUBJECT = "mailto:test@example.com";
  const data = snapshot();
  await s.call(`/api/agent/${a.id}/snapshot`, "POST", data, auth(a));
  await s.call(`/api/agent/${a.id}/snapshot`, "POST", data, auth(a));
  assert.deepEqual(
    s.db
      .prepare("SELECT subscription_id FROM viewer_push_jobs")
      .all()
      .map((r) => r.subscription_id),
    ["pa"],
  );
  const original = globalThis.fetch;
  let calls = 0;
  try {
    globalThis.fetch = async (_url, init) => {
      calls++;
      assert.equal(init.method, "POST");
      assert.ok(init.body.length > 0);
      return new Response("busy", { status: 503 });
    };
    await deliverPush(s.env);
    assert.equal(calls, 1);
    assert.equal(
      s.db.prepare("SELECT attempts FROM viewer_push_jobs").get().attempts,
      1,
    );
    s.db.prepare("UPDATE viewer_push_jobs SET next_at=0").run();
    globalThis.fetch = async () => new Response("accepted", { status: 201 });
    await deliverPush(s.env);
    assert.equal(
      s.db.prepare("SELECT state FROM viewer_push_jobs").get().state,
      "sent",
    );
    s.db.prepare("UPDATE viewer_push_jobs SET state='pending',next_at=0").run();
    globalThis.fetch = async () => new Response("gone", { status: 410 });
    await deliverPush(s.env);
    assert.equal(
      s.db
        .prepare("SELECT count(*) AS n FROM viewer_subscriptions WHERE id='pa'")
        .get().n,
      0,
    );
    assert.equal(
      s.db.prepare("SELECT count(*) AS n FROM viewer_push_jobs").get().n,
      0,
    );
    assert.equal(
      s.db
        .prepare("SELECT count(*) AS n FROM viewer_subscriptions WHERE id='pb'")
        .get().n,
      1,
    );
  } finally {
    globalThis.fetch = original;
  }
});

test("customer removal requires company auth, name confirmation and no linked sites; removes viewer access", async () => {
  const s = setup();
  assert.equal(
    (await s.call("/api/company/customers/test", "DELETE", {})).status,
    401,
  );
  await s.login();
  const customer = await (
    await s.call("/api/company/customers", "POST", { name: "Mistake" })
  ).json();
  s.db
    .prepare("INSERT INTO viewer_users VALUES (?,?,?,?,?,?,?)")
    .run("viewer", customer.id, "viewer", "Viewer", "unused", 0, 1);
  s.db
    .prepare("INSERT INTO viewer_sessions VALUES (?,?,?)")
    .run("session", "viewer", 9999999999999);
  s.db
    .prepare("INSERT INTO viewer_subscriptions VALUES (?,?,?,?,?)")
    .run("sub", "viewer", "https://example.invalid", "{}", 1);
  assert.equal(
    (
      await s.call(`/api/company/customers/${customer.id}`, "DELETE", {
        confirmName: "wrong",
      })
    ).status,
    400,
  );
  const site = await (
    await s.call("/api/company/sites", "POST", {
      name: "Site",
      customerId: customer.id,
    })
  ).json();
  assert.equal(
    (
      await s.call(`/api/company/customers/${customer.id}`, "DELETE", {
        confirmName: "Mistake",
      })
    ).status,
    409,
  );
  assert.equal(
    s.db.prepare("SELECT COUNT(*) AS n FROM viewer_users").get().n,
    1,
  );
  await s.call(`/api/company/sites/${site.id}`, "DELETE");
  assert.equal(
    (
      await s.call(`/api/company/customers/${customer.id}`, "DELETE", {
        confirmName: "Mistake",
      })
    ).status,
    200,
  );
  for (const table of [
    "customers",
    "viewer_users",
    "viewer_sessions",
    "viewer_subscriptions",
  ])
    assert.equal(s.db.prepare(`SELECT COUNT(*) AS n FROM ${table}`).get().n, 0);
  assert.equal(
    s.db
      .prepare(
        "SELECT COUNT(*) AS n FROM audit WHERE action='customer.deleted'",
      )
      .get().n,
    1,
  );
});
test("audit uses stable five-item cursor pages and range deletion leaves outside events and a deletion receipt", async () => {
  const s = setup();
  assert.equal((await s.call("/api/company/audit")).status, 401);
  await s.login();
  for (let i = 0; i < 13; i++)
    s.db
      .prepare("INSERT INTO audit VALUES (?,?,?,?)")
      .run(
        `event-${String(i).padStart(2, "0")}`,
        "test",
        "target",
        1000 + Math.floor(i / 3),
      );
  const overview = await (await s.call("/api/company/overview")).json();
  assert.equal(overview.audit.length, 5);
  let page = await (await s.call("/api/company/audit")).json(),
    ids = page.records.map((r) => r.id);
  s.db
    .prepare("INSERT INTO audit VALUES (?,?,?,?)")
    .run("new", "test", "target", 2000);
  while (page.nextCursor) {
    page = await (
      await s.call(
        `/api/company/audit?cursor=${encodeURIComponent(page.nextCursor)}`,
      )
    ).json();
    assert.ok(page.records.length <= 5);
    ids.push(...page.records.map((r) => r.id));
  }
  assert.equal(ids.length, 13);
  assert.equal(new Set(ids).size, 13);
  assert.equal((await s.call("/api/company/audit?cursor=bad")).status, 400);
  assert.equal(
    (
      await s.call("/api/company/audit/preview", "POST", {
        from: 2000,
        to: 1000,
      })
    ).status,
    400,
  );
  const preview = await (
    await s.call("/api/company/audit/preview", "POST", { from: 1001, to: 1003 })
  ).json();
  assert.equal(preview.count, 6);
  assert.equal(
    (await s.call("/api/company/audit", "DELETE", preview)).status,
    400,
  );
  const result = await (
    await s.call("/api/company/audit", "DELETE", {
      ...preview,
      confirm: "delete-audit-range",
    })
  ).json();
  assert.equal(result.deleted, 6);
  assert.equal(
    s.db
      .prepare(
        "SELECT COUNT(*) AS n FROM audit WHERE created_at>=1001 AND created_at<1003",
      )
      .get().n,
    0,
  );
  assert.equal(
    s.db
      .prepare("SELECT COUNT(*) AS n FROM audit WHERE action='audit.deleted'")
      .get().n,
    1,
  );
  assert.equal(
    s.db.prepare("SELECT COUNT(*) AS n FROM audit WHERE id='new'").get().n,
    1,
  );
});

test("customer delete rolls back viewer removal if a site appears before parent deletion", async () => {
  const s = setup();
  await s.login();
  const customer = await (
    await s.call("/api/company/customers", "POST", { name: "Keep" })
  ).json();
  s.db
    .prepare("INSERT INTO viewer_users VALUES (?,?,?,?,?,?,?)")
    .run("viewer", customer.id, "keep", "Viewer", "unused", 0, 1);
  s.db.exec(
    "CREATE TRIGGER concurrent_site BEFORE DELETE ON customers BEGIN INSERT INTO sites(id,customer_id,name,agent_hash) VALUES ('late',OLD.id,'Late','hash'); END;",
  );
  const response = await s.call(
    `/api/company/customers/${customer.id}`,
    "DELETE",
    { confirmName: "Keep" },
  );
  assert.equal(response.status, 500);
  assert.equal(
    s.db.prepare("SELECT COUNT(*) AS n FROM viewer_users").get().n,
    1,
  );
  assert.equal(s.db.prepare("SELECT COUNT(*) AS n FROM customers").get().n, 1);
  assert.equal(s.db.prepare("SELECT COUNT(*) AS n FROM sites").get().n, 0);
});

test("native viewer bearer sessions isolate customers, ignore cookies, revoke and expire", async () => {
  const s = setup();
  await s.login();
  const a = await s.enroll("A"),
    b = await s.enroll("B");
  const customer = s.db
    .prepare("SELECT customer_id FROM sites WHERE id=?")
    .get(a.id).customer_id;
  const made = await s.call("/api/company/viewers", "POST", {
    customerId: customer,
    name: "Mobile viewer",
    username: "mobile-a",
    password: "customer-password-123",
  });
  const { id } = await made.json();
  const companyCookie = s.getCookie();
  const native = async (path, method = "GET", data, token) =>
    worker.fetch(
      new Request(`https://test.workers.dev/api/mobile/viewer/${path}`, {
        method,
        headers: {
          "Content-Type": "application/json",
          ...(token ? { Authorization: `Bearer ${token}` } : {}),
        },
        body: data === undefined ? undefined : JSON.stringify(data),
      }),
      s.env,
    );
  const response = await native("login", "POST", {
    username: "mobile-a",
    password: "customer-password-123",
  });
  assert.equal(response.status, 200);
  assert.equal(response.headers.get("Set-Cookie"), null);
  const { token, expiresAt } = await response.json();
  assert.match(token, /^mobile\./);
  assert.ok(expiresAt > Date.now());
  assert.ok(
    !JSON.stringify(
      s.db.prepare("SELECT * FROM viewer_sessions").all(),
    ).includes(token),
  );
  assert.equal((await native("overview")).status, 401);
  const view = await (await native("overview", "GET", undefined, token)).json();
  assert.equal(view.role, "VIEWER");
  assert.deepEqual(
    view.sites.map((x) => x.id),
    [a.id],
  );
  assert.ok(!JSON.stringify(view).includes(b.id));
  s.setCookie(undefined);
  assert.equal(
    (
      await s.call("/api/company/overview", "GET", undefined, {
        Authorization: `Bearer ${token}`,
      })
    ).status,
    401,
  );
  s.setCookie(`__Host-bioems-viewer=${token}`);
  assert.equal((await s.call("/api/mobile/viewer/overview")).status, 401);
  assert.equal((await s.call("/api/viewer/overview")).status, 401);
  assert.equal((await native("overview", "POST", {}, token)).status, 405);
  assert.equal((await native("subscriptions", "POST", {}, token)).status, 405);
  assert.equal(
    (
      await s.call(
        "/api/mobile/viewer/login",
        "POST",
        { username: "mobile-a", password: "customer-password-123" },
        { Origin: "https://evil.example" },
      )
    ).status,
    403,
  );
  assert.equal((await native("logout", "POST", {}, token)).status, 200);
  assert.equal((await native("overview", "GET", undefined, token)).status, 401);
  const second = await (
    await native("login", "POST", {
      username: "mobile-a",
      password: "customer-password-123",
    })
  ).json();
  s.db.prepare("UPDATE viewer_sessions SET expires_at=0").run();
  assert.equal(
    (await native("overview", "GET", undefined, second.token)).status,
    401,
  );
  const third = await (
    await native("login", "POST", {
      username: "mobile-a",
      password: "customer-password-123",
    })
  ).json();
  s.setCookie(companyCookie);
  await s.call(`/api/company/viewers/${id}`, "PATCH", { disabled: true });
  assert.equal(
    (await native("overview", "GET", undefined, third.token)).status,
    401,
  );
});

test("company logout revokes a copied cookie without revoking another session", async () => {
  const s = setup();
  await s.login();
  const first = s.getCookie();
  assert.equal((await s.call("/api/company/overview")).status, 200);
  await s.login();
  const second = s.getCookie();
  s.setCookie(first);
  assert.equal((await s.call("/api/company/logout", "POST", {})).status, 200);
  s.setCookie(first);
  assert.equal((await s.call("/api/company/overview")).status, 401);
  s.setCookie(second);
  assert.equal((await s.call("/api/company/overview")).status, 200);
});

test("company cookie requires a current database session, rejects tampering and key rotation", async () => {
  const s = setup();
  await s.login();
  const cookie = s.getCookie();
  s.setCookie(cookie + ".extra");
  assert.equal((await s.call("/api/company/overview")).status, 401);
  s.setCookie(cookie + "; " + cookie);
  assert.equal((await s.call("/api/company/overview")).status, 401);
  s.setCookie(cookie);
  s.env.COMPANY_ADMIN_TOKEN = "c".repeat(40);
  assert.equal((await s.call("/api/company/overview")).status, 401);
});

test("company sessions are stored hashed, reject missing/expired records and preserve origin checks", async () => {
  const s = setup();
  await s.login();
  const cookie = s.getCookie();
  const row = s.db.prepare("SELECT * FROM company_sessions").get();
  assert.equal(typeof row.token_hash, "string");
  assert.ok(!JSON.stringify(row).includes(cookie));
  assert.ok(!JSON.stringify(row).includes(s.env.COMPANY_ADMIN_TOKEN));
  assert.equal(
    (
      await s.call(
        "/api/company/logout",
        "POST",
        {},
        { Origin: "https://attacker.invalid" },
      )
    ).status,
    403,
  );
  assert.equal((await s.call("/api/company/overview")).status, 200);
  s.db.prepare("UPDATE company_sessions SET expires_at=?").run(Date.now() - 1);
  assert.equal((await s.call("/api/company/overview")).status, 401);
  await worker.scheduled({}, s.env);
  assert.equal(
    s.db.prepare("SELECT count(*) AS n FROM company_sessions").get().n,
    0,
  );
  // A correctly signed cookie without a durable record is a legacy/revoked session.
  s.setCookie(cookie);
  assert.equal((await s.call("/api/company/overview")).status, 401);
});
