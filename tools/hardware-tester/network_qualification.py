"""Read-only network evidence collector; not a physical qualification verdict."""
import argparse
import datetime
import json
import ssl
import time
import urllib.request
import urllib.parse
import uuid
import getpass


class NetworkObserver:
    def __init__(self, origin, token, ca_file=None):
        parsed = urllib.parse.urlsplit(origin)
        if parsed.scheme != "https" or parsed.hostname not in ("localhost", "127.0.0.1", "::1") or parsed.username or parsed.password or parsed.path not in ("", "/") or parsed.query or parsed.fragment:
            raise ValueError("Use the certificate-matching local HTTPS loopback origin")
        self.origin = origin.rstrip("/")
        self.token = token
        self.context = ssl.create_default_context(cafile=ca_file)

    def request(self, path, payload=None):
        request = urllib.request.Request(self.origin + "/api/v1/" + path,
                                         data=None if payload is None else json.dumps(payload).encode("utf-8"),
                                         headers={"Authorization": "Bearer " + self.token, "Content-Type": "application/json"})
        # Do not forward credentials to redirects.
        class NoRedirect(urllib.request.HTTPRedirectHandler):
            def redirect_request(self, *args, **kwargs):
                return None
        opener = urllib.request.build_opener(urllib.request.ProxyHandler({}),
            urllib.request.HTTPSHandler(context=self.context), NoRedirect())
        with opener.open(request, timeout=5) as response:
            return json.load(response)

    def get(self, path):
        return self.request(path)

    def login(self, username, password):
        result = self.request("auth/login", {"username": username, "password": password})
        if result.get("password_change_required") or result.get("user", {}).get("role") != "ADMIN":
            raise ValueError("Active ADMIN account without pending password change required")
        token = result.get("access_token")
        if not isinstance(token, str) or not token:
            raise ValueError("Missing access token")
        self.token = token

    def controllers(self):
        rows = self.get("network-settings")["controllers"]
        return [{"id": str(uuid.UUID(row["id"])), "name": str(row["name"]), "site": str(row["site"])} for row in rows]

    def telemetry(self, site, device):
        rows = self.get("dashboard/latest-telemetry")
        return [{key: row[key] for key in ("time", "site", "device", "sensor", "sensorType", "unit", "value")}
                for row in rows if row.get("site") == site and row.get("device") == device]

    def observe(self, binding):
        binding = str(uuid.UUID(binding))
        state = self.get("network-settings/" + binding)
        transport = state.get("transport")
        if transport not in ("ethernet", "wifi", "bluetooth", "offline", "unknown"):
            raise ValueError("Unexpected transport")
        return {"binding": binding, "observedAt": datetime.datetime.now(datetime.timezone.utc).isoformat(),
                "transport": transport, "receivedAt": state.get("receivedAt"),
                "revision": state.get("revision"), "appliedRevision": state.get("appliedRevision"),
                "policyError": state.get("policyError")}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--origin", default="https://localhost")
    parser.add_argument("--ca-file")
    parser.add_argument("--binding", required=True)
    parser.add_argument("--output", required=True)
    parser.add_argument("--duration", type=int, default=300)
    args = parser.parse_args()
    if not 1 <= args.duration <= 86400:
        parser.error("duration must be 1..86400 seconds")
    observer = NetworkObserver(args.origin, getpass.getpass("Customer ADMIN access token: "), args.ca_file)
    deadline = time.monotonic() + args.duration
    with open(args.output, "x", encoding="utf-8") as output:
        while time.monotonic() < deadline:
            try:
                record = observer.observe(args.binding)
            except (OSError, ValueError) as exc:
                record = {"observedAt": datetime.datetime.now(datetime.timezone.utc).isoformat(),
                          "error": type(exc).__name__, "transport": "unknown"}
            output.write(json.dumps(record) + "\n")
            output.flush()
            print(json.dumps(record), flush=True)
            time.sleep(2)


if __name__ == "__main__":
    main()
