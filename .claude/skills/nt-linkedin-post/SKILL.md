---
name: nt-linkedin-post
description: Posts one of the prepared Nt LinkedIn posts in assets/social/linkedin (one folder per post, an image and a .txt caption) to the open-nt page on LinkedIn, with LinkedIn's own REST API. Use this skill whenever the user asks to post, publish or queue an Nt post or series on LinkedIn, names one of the post folders (nt-linkedin-*, nt-zephyr-*, nt-new-*, nt-flags-*), asks what has been posted so far, or needs the LinkedIn token set up or renewed.
---

# Posting an Nt post to LinkedIn

Each post is a folder in `assets/social/linkedin/`, named after the post, holding `<name>.png` (1080 x 1350) and
`<name>.txt` (the caption). `scripts/post.py` of this skill publishes one to the **open-nt** page with LinkedIn's
REST API (the Images API for the picture, then the Posts API). It needs only Python's standard library.

Do not use the Astutesys connector's LinkedIn tools for these posts: they post to the Astute Systems page, which is
a different page.

A published post is public, and the API has no drafts and no scheduling: creating a post publishes it. So the order
is always: dry run, show, confirm, publish.

## Steps

1. **Find the post.** Take the folder the user named. For "the next one", read `assets/social/linkedin/posted.tsv`
   (name, post id, date; the script writes it) and take the first post of the series, in number order, that is not in
   it.
2. **Dry run:** `python3 .claude/skills/nt-linkedin-post/scripts/post.py assets/social/linkedin/<name>`. It prints the
   page, the image and the caption, and sends nothing.
3. **Show the user** that text and the image name, and wait for a yes. A go-ahead for one post is not one for the
   next. Use the caption unchanged; if the user wants other words, edit the `.txt` file first, so the repository keeps
   what was posted.
4. **Publish:** the same command with `--publish`. It prints the post's id and address and adds a line to
   `posted.tsv`; commit that file with the user's next commit. The script refuses a post that is already in
   `posted.tsv` unless `--again` is given, which needs the user's say.
5. **If LinkedIn refuses**, give the user the answer as printed. 401 means the token has expired (they last 60 days):
   see "Setting up". 403 means the token lacks `w_organization_social` or the member has no role on the page. 426, or
   a message that the version is not active, means `LINKEDIN_VERSION` is too old: set it to a current `YYYYMM` from
   https://learn.microsoft.com/en-us/linkedin/marketing/versioning and change `DEFAULT_VERSION` in the script.

## A series

The captions of a series refer to each other ("over the next seven posts"), so post them in number order and never
two of one series on the same day. The API cannot schedule: to spread a series, post one each time the user asks, or
offer a scheduled task (the `schedule` skill) that reminds them. Never publish from a scheduled run without the
user's confirmation of that post.

## Setting up (once, and every 60 days for the token)

Only the user can do this, in a browser; walk them through it and never ask them to paste the token into the chat.

1. At https://www.linkedin.com/developers/apps create an app and name the open-nt page as its company; a page
   administrator verifies it.
2. On the app's Products tab, request **Community Management API**. LinkedIn reviews the request; until it is granted
   the token cannot post for a page.
3. Under Auth, open the **OAuth token generator tool**, tick `w_organization_social` (and `rw_organization_admin`,
   which `--check` uses to list the pages) and sign in as a member who is an administrator or content admin of
   the page.
4. Fill in the settings in `.env` at the top of the repository, which git ignores and which must stay mode 600
   (`~/.config/nt-linkedin/config` works too, with the same lines):

   ```
   LINKEDIN_ACCESS_TOKEN=<the token>
   LINKEDIN_ORGANIZATION=<the number in linkedin.com/company/<number>/admin>
   LINKEDIN_VERSION=202611
   ```

5. `post.py --check` lists the pages the token can act for; the organization number must be among them.

## What not to do

- Do not print, log or commit the token, or pass it on a command line; the script reads it from `.env`. Do not read `.env` aloud either: it holds other keys.
- Do not publish without the user's confirmation of that exact post.
- Do not post to a member's own profile: this skill is for the open-nt page.
