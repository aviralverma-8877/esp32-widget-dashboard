import { ESPLoader, Transport, SparkMD5 } from "./vendor.js";
import { sha256, version } from "./release.js";

const $ = selector => document.querySelector(selector);
const button = $("#connect"), status = $("#status"), progress = $("progress");
const modes = [...document.querySelectorAll("[name=mode]")];
const ack = $("#ack");
const supported = window.isSecureContext && !!navigator.serial;
let busy = false;
const full = () => modes[1].checked;
const md5 = bytes => SparkMD5.ArrayBuffer.hash(bytes.slice().buffer);
function report(text, error = false) {
  status.textContent = text;
  status.classList.toggle("error", error);
}
function render() {
  $("#warning").hidden = !full();
  for (const field of [...modes, ack]) field.disabled = busy;
  button.disabled = busy || !supported || (full() && !ack.checked);
  button.textContent = busy ? "Working…" : "Connect via USB";
}
function ready() {
  progress.hidden = true;
  report(supported ? "You’ll confirm before anything is written." :
    "Open this page over HTTPS or localhost in desktop Chrome or Edge.", !supported);
  render();
}
$("#version").textContent = version;
modes.forEach(field => field.onchange = () => { ack.checked = false; ready(); });
ack.onchange = render;
window.onbeforeunload = event => {
  if (busy) { event.preventDefault(); event.returnValue = ""; }
};
ready();

button.onclick = async () => {
  if (button.disabled) return;
  const install = full();
  let transport, loader, connected = false, written = false;
  busy = true;
  render();
  progress.hidden = true;
  try {
    const port = await navigator.serial.requestPort();
    report("Checking firmware download…");
    const response = await fetch("./dashboard.bin", {cache:"no-store"});
    if (!response.ok) throw Error("Firmware download failed. Reload and try again.");
    const bytes = new Uint8Array(await response.arrayBuffer());
    const hash = new Uint8Array(await crypto.subtle.digest("SHA-256", bytes));
    if (Array.from(hash, b => b.toString(16).padStart(2,"0")).join("") !== sha256)
      throw Error("Firmware checksum mismatch. Reload the page and retry.");
    report("Identifying the board…");
    transport = new Transport(port);
    loader = new ESPLoader({transport, baudrate: 460800, enableTracing: false});
    await loader.main();
    connected = true;
    if (loader.chip.CHIP_NAME !== "ESP32" || await loader.detectFlashSize() !== "4MB")
      throw Error("This installer requires a classic ESP32 with 4 MB flash.");
    if (!install && await loader.flashMd5sum(0x8000,4096) !== md5(bytes.slice(0x8000,0x9000)))
      throw Error("Different partition layout. Check the board and use First install only if you can discard its settings.");
    const action = install ? "Replace the original firmware and overwrite settings" : "Update the dashboard and keep settings";
    if (!confirm(action + " on this SmartEQ ESP32? Keep the USB cable connected.")) {
      report("Cancelled. Nothing was written.");
      return;
    }
    const address = install ? 0 : 0x10000;
    progress.value = 0;
    progress.hidden = false;
    report("Writing firmware. Keep USB connected…");
    await loader.writeFlash({
      fileArray: [{data: bytes.slice(address), address}],
      flashMode:"keep", flashFreq:"keep", flashSize:"keep", compress:true,
      eraseAll:false, calculateMD5Hash: md5,
      reportProgress: (_index, done, total) => {
        progress.value = Math.floor(100 * done / total);
        report(done === total ? "Verifying flash…" : "Writing firmware · " + progress.value + "%");
      }
    });
    written = true;
    progress.value = 100;
    report(install ? "Verified. Scan the QR code on the display to set up Wi-Fi." :
      "Update verified. Your dashboard will restart with its saved settings.");
  } catch (error) {
    report(error.name === "NotFoundError" ? "No port selected. Choose a USB serial port to continue." :
      (error.message || "Connection failed. Check your USB cable and retry."), true);
  } finally {
    try { if (connected) await loader.after("hard_reset"); }
    catch { if (written) report("Flash verified. Press RESET to restart the dashboard."); }
    try { if (transport) await transport.disconnect(); } catch {}
    busy = false;
    ack.checked = false;
    render();
  }
};
