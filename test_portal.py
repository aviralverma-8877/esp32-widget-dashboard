"""Browser smoke test. Run from the project root with Playwright Chromium."""
from pathlib import Path
from urllib.parse import parse_qs, urlsplit
from playwright.sync_api import sync_playwright

html = Path("src/portal.h").read_text().split('R"HTML(')[1].split(')HTML"')[0]
posts, alerts, errors = [], [], []


def respond(route):
    path = urlsplit(route.request.url).path
    if path == "/settings":
        route.fulfill(json={"token": "nonce", "ssid": "Old", "seconds": 30})
    elif path == "/networks":
        route.fulfill(json=["New & <b>home</b>"])
    elif path == "/save":
        posts.append(parse_qs(route.request.post_data))
        route.fulfill(body="Saved")
    else:
        route.fulfill(content_type="text/html", body=html)


with sync_playwright() as pw:
    browser = pw.chromium.launch()
    page = browser.new_page(viewport={"width": 360, "height": 760})
    page.route("**/*", respond)
    page.on("dialog", lambda d: (alerts.append(d.message), d.accept()))
    page.on("pageerror", lambda e: errors.append(str(e)))
    page.goto("http://192.168.4.1/")
    page.wait_for_selector("button:enabled")
    assert page.input_value("[name=ssid]") == "Old"
    assert page.locator("[name=seconds]").count() == 0
    assert page.evaluate("document.body.scrollWidth <= innerWidth")
    page.select_option("#nearby", index=1)
    page.click("button")
    assert alerts and not posts
    page.fill("[name=pass]", "testpass")
    page.uncheck("[name=Clock]")
    page.uncheck("[name=Network]")
    page.click("button")
    assert len(alerts) == 2 and not posts
    page.check("[name=Weather]")
    page.click("button")
    page.wait_for_url("**/save")
    assert posts[0]["ssid"] == ["New & <b>home</b>"]
    assert posts[0]["token"] == ["nonce"] and "Weather" in posts[0]
    assert "seconds" not in posts[0]
    assert not errors, errors
    browser.close()
print("Portal smoke test passed")
