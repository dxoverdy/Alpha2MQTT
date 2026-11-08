# Reads OTA_PASSWORD from include/secrets.h and hands it to espota, so the password only
# lives in one (git-ignored) place.
import os
import re

Import("env")  # noqa: F821 - provided by PlatformIO

secrets_path = os.path.join(env.subst("$PROJECT_DIR"), "include", "secrets.h")  # noqa: F821

try:
    with open(secrets_path, encoding="utf-8") as f:
        match = re.search(r'^\s*#define\s+OTA_PASSWORD\s+"([^"]*)"', f.read(), re.MULTILINE)
except FileNotFoundError:
    match = None

if not match or not match.group(1):
    print("ota_auth.py: OTA_PASSWORD not found in include/secrets.h - OTA upload will be refused")
else:
    env.Append(UPLOADERFLAGS=["--auth=" + match.group(1)])  # noqa: F821
