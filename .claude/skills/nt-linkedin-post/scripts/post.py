#!/usr/bin/env python3
"""Posts one prepared Nt post (a folder with <name>.png and <name>.txt) to a LinkedIn page with LinkedIn's REST API.

    post.py <post folder>              shows what would be posted and sends nothing
    post.py <post folder> --publish    uploads the image and publishes the post, which is public
    post.py --check                    checks the token and lists the pages it can act for

Settings come from the environment, from .env at the top of the repository or from ~/.config/nt-linkedin/config
(KEY=value lines, mode 600; .env is ignored by git):
    LINKEDIN_ACCESS_TOKEN   a token with the w_organization_social permission
    LINKEDIN_ORGANIZATION   the numeric id of the page (the number in linkedin.com/company/<id>/admin)
    LINKEDIN_VERSION        the API version, YYYYMM (default below; a version lives for about a year)

Each published post is recorded in posted.tsv beside the post folders, and is not posted twice without --again.
Needs only the Python standard library.
"""
import argparse
import datetime
import json
import os
import re
import sys
import urllib.error
import urllib.request

API = "https://api.linkedin.com/rest"
DEFAULT_VERSION = "202611"
CONFIG = os.path.expanduser("~/.config/nt-linkedin/config")
DOTENV = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "..", ".env"))
RESERVED = r"\|{}@[]()<>*_~"  # little text format: these need a backslash; "#" is handled apart, for hashtags


def settings():
    values = {}
    for path in (CONFIG, DOTENV):  # the later file wins
        if not os.path.exists(path):
            continue
        if os.stat(path).st_mode & 0o077:
            sys.exit(f"{path} can be read by others: run chmod 600 on it")
        for line in open(path):
            line = line.strip()
            if line.startswith("LINKEDIN_") and "=" in line:
                key, value = line.split("=", 1)
                if value.strip():
                    values[key.strip()] = value.strip().strip('"').strip("'")
    for key in ("LINKEDIN_ACCESS_TOKEN", "LINKEDIN_ORGANIZATION", "LINKEDIN_VERSION"):
        if os.environ.get(key):
            values[key] = os.environ[key]
    values.setdefault("LINKEDIN_VERSION", DEFAULT_VERSION)
    return values


def escape(text):
    """The caption in LinkedIn's little text format: reserved characters escaped, hashtags left as they are."""
    out = []
    for i, c in enumerate(text):
        if c in RESERVED:
            out.append("\\" + c)
        elif c == "#" and not (i + 1 < len(text) and (text[i + 1].isalnum() or text[i + 1] == "_")):
            out.append("\\#")
        else:
            out.append(c)
    return "".join(out)


def call(conf, method, url, body=None, data=None):
    headers = {"Authorization": "Bearer " + conf["LINKEDIN_ACCESS_TOKEN"]}
    if url.startswith(API):
        headers["Linkedin-Version"] = conf["LINKEDIN_VERSION"]
        headers["X-Restli-Protocol-Version"] = "2.0.0"
    if body is not None:
        data = json.dumps(body).encode()
        headers["Content-Type"] = "application/json"
    request = urllib.request.Request(url, data=data, method=method, headers=headers)
    try:
        with urllib.request.urlopen(request, timeout=60) as reply:
            text = reply.read().decode("utf-8", "replace")
            return reply.status, reply.headers, json.loads(text) if text.strip().startswith("{") else {}
    except urllib.error.HTTPError as e:
        sys.exit(f"LinkedIn answered {e.code} to {method} {url.split('?')[0]}:\n{e.read().decode('utf-8', 'replace')}")


def need(conf, *keys):
    missing = [k for k in keys if not conf.get(k)]
    if missing:
        sys.exit("Not set: " + ", ".join(missing) + f". Fill them in in {DOTENV} (see SKILL.md, \"Setting up\").")


def check(conf):
    need(conf, "LINKEDIN_ACCESS_TOKEN")
    _, _, reply = call(conf, "GET", API + "/organizationAcls?q=roleAssignee")
    rows = reply.get("elements", [])
    if not rows:
        print("The token works, but it lists no page that its member has a role on.")
    for row in rows:
        print(row.get("organization"), row.get("role"), row.get("state"))
    print("LINKEDIN_ORGANIZATION is", conf.get("LINKEDIN_ORGANIZATION") or "not set")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("folder", nargs="?")
    parser.add_argument("--publish", action="store_true", help="publish; without it nothing is sent")
    parser.add_argument("--again", action="store_true", help="post even if posted.tsv says it was posted")
    parser.add_argument("--check", action="store_true", help="check the token and list its pages")
    args = parser.parse_args()
    conf = settings()
    if args.check:
        return check(conf)
    if not args.folder:
        parser.error("give a post folder")

    folder = os.path.abspath(args.folder)
    name = os.path.basename(folder)
    image, caption = os.path.join(folder, name + ".png"), os.path.join(folder, name + ".txt")
    for path in (image, caption):
        if not os.path.exists(path):
            sys.exit(f"missing {path}")
    text = open(caption, encoding="utf-8").read().strip()
    if len(text) > 3000:
        sys.exit(f"the caption has {len(text)} characters; LinkedIn takes 3000")
    log = os.path.join(os.path.dirname(folder), "posted.tsv")
    if os.path.exists(log) and not args.again:
        for line in open(log):
            if line.split("\t")[0] == name:
                sys.exit(f"{name} was already posted: {line.strip()}\n(--again posts it once more)")

    author = "urn:li:organization:" + conf.get("LINKEDIN_ORGANIZATION", "<LINKEDIN_ORGANIZATION>")
    post = {"author": author, "commentary": escape(text), "visibility": "PUBLIC",
            "distribution": {"feedDistribution": "MAIN_FEED", "targetEntities": [], "thirdPartyDistributionChannels": []},
            "lifecycleState": "PUBLISHED", "isReshareDisabledByAuthor": False}
    alt = re.sub(r"\s+", " ", text.split("\n")[0])[:120]

    if not args.publish:
        print(f"Would post to {author} (API version {conf['LINKEDIN_VERSION']}), with {image}:\n")
        print(text)
        print("\nNothing was sent. Run again with --publish to post it; that is public.")
        return
    need(conf, "LINKEDIN_ACCESS_TOKEN", "LINKEDIN_ORGANIZATION")

    _, _, reply = call(conf, "POST", API + "/images?action=initializeUpload", {"initializeUploadRequest": {"owner": author}})
    urn, upload = reply["value"]["image"], reply["value"]["uploadUrl"]
    call(conf, "PUT", upload, data=open(image, "rb").read())
    post["content"] = {"media": {"id": urn, "altText": alt}}
    status, headers, _ = call(conf, "POST", API + "/posts", post)
    post_id = headers.get("x-restli-id", "")
    with open(log, "a") as f:
        f.write(f"{name}\t{post_id}\t{datetime.date.today().isoformat()}\n")
    print(f"Published ({status}): {post_id}\nhttps://www.linkedin.com/feed/update/{post_id}/")


if __name__ == "__main__":
    main()
