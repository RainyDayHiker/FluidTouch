"""Spike S5, PC side (specs/06-test-and-spikes.md, S5 procedure; D115, D116).

Checks the app registration and the requests the display will make, with nothing but the
standard library: device sign-in, the app folder's listing, one refresh of the token, and a
download of the largest file in the folder. Prints times and sizes. Stores nothing.

    python specs/spikes/s5_onedrive.py <client id> [--no-download]
"""
import json
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

AUTHORITY = "https://login.microsoftonline.com/consumers/oauth2/v2.0"
SCOPE = "Files.ReadWrite.AppFolder offline_access"
LIST_URL = "https://graph.microsoft.com/v1.0/me/drive/special/approot/children"


def post_form(url, fields):
    data = urllib.parse.urlencode(fields).encode()
    req = urllib.request.Request(url, data=data, method="POST")
    try:
        with urllib.request.urlopen(req, timeout=30) as r:
            body = r.read()
            return r.status, body
    except urllib.error.HTTPError as e:
        return e.code, e.read()


def get(url, token=None):
    req = urllib.request.Request(url)
    if token:
        req.add_header("Authorization", "Bearer " + token)
    with urllib.request.urlopen(req, timeout=60) as r:
        return r.status, r.read()


def sign_in(client_id):
    t0 = time.time()
    status, body = post_form(AUTHORITY + "/devicecode", {"client_id": client_id, "scope": SCOPE})
    if status != 200:
        sys.exit(f"devicecode: HTTP {status}: {body.decode(errors='replace')}")
    code = json.loads(body)
    print(f"devicecode: {len(body)} bytes in {time.time() - t0:.2f} s")
    print()
    print("  " + code["message"])
    print()
    interval = int(code.get("interval", 5))
    deadline = time.time() + int(code.get("expires_in", 900))
    while time.time() < deadline:
        time.sleep(interval)
        status, body = post_form(AUTHORITY + "/token", {
            "grant_type": "urn:ietf:params:oauth:grant-type:device_code",
            "client_id": client_id,
            "device_code": code["device_code"],
        })
        reply = json.loads(body)
        if status == 200:
            print(f"token: {len(body)} bytes")
            return reply
        error = reply.get("error")
        if error == "authorization_pending":
            continue
        if error == "slow_down":
            interval += 5
            continue
        sys.exit(f"token: {error}: {reply.get('error_description', '')}")
    sys.exit("token: the code expired")


def refresh(client_id, refresh_token):
    t0 = time.time()
    status, body = post_form(AUTHORITY + "/token", {
        "grant_type": "refresh_token",
        "client_id": client_id,
        "refresh_token": refresh_token,
        "scope": SCOPE,
    })
    if status != 200:
        sys.exit(f"refresh: HTTP {status}: {body.decode(errors='replace')}")
    print(f"refresh: {len(body)} bytes in {time.time() - t0:.2f} s")
    return json.loads(body)


def describe(tokens):
    access = tokens.get("access_token", "")
    refresh_token = tokens.get("refresh_token", "")
    print(f"  access token {len(access)} chars, expires in {tokens.get('expires_in')} s;"
          f" refresh token {len(refresh_token)} chars; scope '{tokens.get('scope')}'")


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if len(args) != 1:
        sys.exit(__doc__)
    client_id = args[0]
    download = "--no-download" not in sys.argv

    tokens = sign_in(client_id)
    describe(tokens)
    tokens = refresh(client_id, tokens["refresh_token"])
    describe(tokens)

    t0 = time.time()
    status, body = get(LIST_URL, tokens["access_token"])
    items = json.loads(body).get("value", [])
    print(f"list: {len(body)} bytes, {len(items)} items in {time.time() - t0:.2f} s")
    files = [i for i in items if "file" in i]
    for i in items:
        kind = "file" if "file" in i else "folder"
        print(f"  {i['name']}  {i.get('size', 0):,} bytes  {kind}  {i.get('lastModifiedDateTime', '')}")
    if not files:
        print("The app folder has no files: copy the reference job into OneDrive\\Apps\\<app name>.")
        return
    if not download:
        return
    biggest = max(files, key=lambda i: i.get("size", 0))
    url = biggest.get("@microsoft.graph.downloadUrl")
    if not url:
        sys.exit("list: no @microsoft.graph.downloadUrl on the file")
    print(f"downloadUrl: {len(url)} chars, host {urllib.parse.urlparse(url).hostname}")
    t0 = time.time()
    status, data = get(url)
    seconds = time.time() - t0
    name = "s5_" + biggest["name"]
    with open(name, "wb") as f:
        f.write(data)
    print(f"download: {len(data):,} bytes in {seconds:.2f} s ({len(data) / 1024 / max(seconds, 0.001):.0f} KB/s)"
          f" to {name}; size in the list {biggest.get('size'):,}")


if __name__ == "__main__":
    main()
