import asyncio
from playwright.async_api import async_playwright

async def main():
    async with async_playwright() as p:
        browser = await p.chromium.launch(headless=True, executable_path="/root/.cache/ms-playwright/chromium-1234/chrome-linux64/chrome")
        ctx = await browser.new_context(accept_downloads=True)
        page = await ctx.new_page()
        await page.goto("https://motifect.itch.io/motifect-daily-life-motion-pack", wait_until="networkidle", timeout=60000)
        async with page.expect_download(timeout=120000) as dl_info:
            await page.click(".download_btn")
        dl = await dl_info.value
        await dl.save_as("/root/giochi/huntix/_anim_sources/motifect.zip")
        print("saved", dl.suggested_filename)
        await browser.close()

asyncio.run(main())
