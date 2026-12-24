"""Sends a firmware file to the board over Wi-Fi, through its update page.

Used by `pio run -d firmware -e waveshare_s3_lcd_21_ota -t upload`, or by hand:

    python firmware/scripts/upload_wifi.py firmware.bin

Environment variables:
    FLIGHT_RADAR_PIN   the PIN of the board; asked for when not set
    FLIGHT_RADAR_HOST  name or address of the board, flightradar.local by default
"""

import getpass
import http.client
import os
import sys
import urllib.parse

# The board erases flash while it receives, so allow it some time.
TIMEOUT_S = 60


def request(host, method, path, body=None, headers=None):
    connection = http.client.HTTPConnection(host, 80, timeout=TIMEOUT_S)
    try:
        connection.request(method, path, body, headers or {})
        response = connection.getresponse()
        return response, response.read().decode("utf-8", "replace")
    finally:
        connection.close()


def log_in(host, pin):
    """Returns the session cookie."""
    response, _ = request(
        host,
        "POST",
        "/login",
        urllib.parse.urlencode({"pin": pin}),
        {"Content-Type": "application/x-www-form-urlencoded"},
    )
    cookie = response.getheader("Set-Cookie")
    if not cookie:
        sys.exit("The board did not accept the PIN. After five wrong ones it waits a minute.")
    return cookie.split(";", 1)[0]


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    with open(sys.argv[1], "rb") as file:
        firmware = file.read()
    host = os.environ.get("FLIGHT_RADAR_HOST", "flightradar.local")
    try:
        pin = os.environ.get("FLIGHT_RADAR_PIN") or getpass.getpass(f"PIN of {host}: ")
        cookie = log_in(host, pin)
        print(f"Sending {len(firmware)} bytes to {host}...", flush=True)
        response, text = request(
            host,
            "POST",
            "/update",
            firmware,
            {"Content-Type": "application/octet-stream", "Cookie": cookie},
        )
    except (OSError, http.client.HTTPException) as error:
        sys.exit(f"No connection with {host}: {error}")
    if response.status != 200:
        sys.exit(f"Not installed: {text}")
    print(text)


if __name__ == "__main__":
    main()
