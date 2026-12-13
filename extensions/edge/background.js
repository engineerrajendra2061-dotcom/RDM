const NATIVE_HOST_NAME = "org.rdm.native_host";

const DEFAULT_SETTINGS = {
  interceptDownloads: false
};

function isHttpUrl(url) {
  return typeof url === "string" && (url.startsWith("http://") || url.startsWith("https://"));
}

async function getSettings() {
  const stored = await chrome.storage.local.get(DEFAULT_SETTINGS);
  return { ...DEFAULT_SETTINGS, ...stored };
}

function sendNativeCommand(payload) {
  return new Promise((resolve) => {
    try {
      chrome.runtime.sendNativeMessage(NATIVE_HOST_NAME, payload, (response) => {
        if (chrome.runtime.lastError) {
          resolve({ ok: false, error: chrome.runtime.lastError.message });
          return;
        }
        resolve(response || { ok: false, error: "Empty response from RDM native host." });
      });
    } catch (err) {
      resolve({ ok: false, error: String(err) });
    }
  });
}

chrome.runtime.onInstalled.addListener(() => {
  chrome.contextMenus.removeAll(() => {
    chrome.contextMenus.create({
      id: "rdm-download-link",
      title: "Download with RDM",
      contexts: ["link", "image", "video", "audio"]
    });
  });
});

chrome.contextMenus.onClicked.addListener(async (info, tab) => {
  if (info.menuItemId !== "rdm-download-link") {
    return;
  }
  const url = info.linkUrl || info.srcUrl;
  if (!isHttpUrl(url)) {
    return;
  }
  await sendNativeCommand({
    type: "add_download",
    url,
    referrer: tab && tab.url ? tab.url : "",
    start_immediately: true
  });
});

chrome.downloads.onCreated.addListener(async (downloadItem) => {
  const settings = await getSettings();
  if (!settings.interceptDownloads) {
    return;
  }
  const url = downloadItem.finalUrl || downloadItem.url;
  if (!isHttpUrl(url)) {
    return;
  }

  const reply = await sendNativeCommand({
    type: "add_download",
    url,
    filename: downloadItem.filename || "",
    referrer: downloadItem.referrer || "",
    start_immediately: true
  });

  if (reply && reply.ok) {
    try {
      await chrome.downloads.cancel(downloadItem.id);
      await chrome.downloads.erase({ id: downloadItem.id });
    } catch (_) {
      // Ignore if download finished before cancellation
    }
  }
});

chrome.runtime.onMessage.addListener((message, _sender, sendResponse) => {
  if (!message || !message.type) {
    sendResponse({ ok: false, error: "Invalid message." });
    return false;
  }

  if (message.type === "ping" || message.type === "get_status" || message.type === "add_download") {
    sendNativeCommand(message).then(sendResponse);
    return true;
  }

  if (message.type === "get_settings") {
    getSettings().then(sendResponse);
    return true;
  }

  if (message.type === "set_settings") {
    chrome.storage.local.set(message.settings || {}).then(() => getSettings()).then(sendResponse);
    return true;
  }

  return false;
});
