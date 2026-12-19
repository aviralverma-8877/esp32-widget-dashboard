"""Browser smoke test. Run from the project root with Playwright Chromium."""
import os
from pathlib import Path
from urllib.parse import parse_qs, urlsplit
from playwright.sync_api import sync_playwright

html = Path("src/portal.h").read_text().split('R"HTML(')[1].split(')HTML"')[0]
posts, errors = [], []


def respond(route):
    path = urlsplit(route.request.url).path
    if path == "/settings":
        route.fulfill(json={"token": "nonce", "ssid": "Old", "seconds": 30, "startup": "Network", "hasKey": False})
    elif path == "/networks":
        route.fulfill(json=["New & <b>home</b>"])
    elif path == "/save":
        posts.append(parse_qs(route.request.post_data))
        if len(posts) == 1:
            route.fulfill(status=400, body="Check coordinates.")
        else:
            route.fulfill(body="Saved")
    else:
        route.fulfill(content_type="text/html", body=html)


with sync_playwright() as pw:
    browser = pw.chromium.launch(channel=os.getenv("BROWSER_CHANNEL"))
    page = browser.new_page(viewport={"width": 360, "height": 760})
    page.route("**/*", respond)
    page.on("pageerror", lambda e: errors.append(str(e)))
    page.goto("http://192.168.4.1/")
    page.wait_for_selector("button:enabled")
    assert page.input_value("[name=ssid]") == "Old"
    assert page.locator("[name=seconds]").count() == 0
    assert page.evaluate("document.body.scrollWidth <= innerWidth")
    assert page.input_value("[name=startup]") == "Network"
    assert page.is_disabled("[name=startup] option:text-is('Weather')")
    page.select_option("#nearby", index=1)
    page.click("button")
    assert "password" in page.inner_text("#status") and not posts
    page.check("[name=open]")
    assert page.is_disabled("[name=pass]")
    page.uncheck("[name=open]")
    page.fill("[name=pass]", "testpass")
    page.uncheck("[name=Clock]")
    page.uncheck("[name=Network]")
    page.click("button")
    assert "at least one" in page.inner_text("#status") and not posts
    assert page.input_value("[name=startup]") == ""
    page.check("[name=Stock]")
    assert "Finnhub" in page.inner_text("#status")
    page.fill("[name=key]", "sample")
    page.fill("[name=symbol]", "mu")
    page.check("[name=clear]")
    assert "Disable Stock" in page.inner_text("#status")
    page.uncheck("[name=clear]")
    page.check("[name=Weather]")
    page.click("button")
    page.get_by_text("Check coordinates.").wait_for()
    assert page.input_value("[name=pass]") == "testpass"
    page.select_option("[name=startup]", "Weather")
    page.click("button")
    page.locator("#status").get_by_text("Saved", exact=True).wait_for()
    assert posts[1]["startup"] == ["Weather"] and posts[1]["symbol"] == ["MU"]
    assert posts[0]["ssid"] == ["New & <b>home</b>"]
    assert posts[0]["token"] == ["nonce"] and "Weather" in posts[0]
    assert "seconds" not in posts[0]
    assert not errors, errors
    browser.close()
print("Portal smoke test passed")
