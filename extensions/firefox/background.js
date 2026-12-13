const api = typeof browser !== "undefined" ? browser : chrome;
const NATIVE_HOST_NAME = "org.rdm.native_host";
const DEFAULT_SETTINGS = { interceptDownloads: false };

function isHttpUrl(url) {
  return typeof url === "string" && (url.startsWith("http://") || url.startsWith("https://"));
}

async function getSettings() {
  const stored = await api.storage.local.get(DEFAULT_SETTINGS);
  return { ...DEFAULT_SETTINGS, ...stored };
}

async function sendNativeCommand(payload) {
  try {
    const resp = await api.runtime.sendNativeMessage(NATIVE_HOST_NAME, payload);
    return resp || { ok: false, error: "Empty response from RDM native host." };
  } catch (err) {
    return { ok: false, error: String(err) };
  }
}

api.runtime.onInstalled.addListener(() => {
  api.contextMenus.removeAll().then(() => {
    api.contextMenus.create({
      id: "rdm-download-link",
      title: "Download with RDM",
      contexts: ["link", "image", "video", "audio"]
    });
  });
});

api.contextMenus.onClicked.addListener(async (info, tab) => {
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

api.downloads.onCreated.addListener(async (downloadItem) => {
  const settings = await getSettings();
  if (!settings.interceptDownloads) {
    return;
  }
  const url = downloadItem.url;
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
      await api.downloads.cancel(downloadItem.id);
      await api.downloads.erase({ id: downloadItem.id });
    } catch (_) {
    }
  }
});

api.runtime.onMessage.addListener((message) => {
  if (!message || !message.type) {
    return Promise.resolve({ ok: false, error: "Invalid message." });
  }
  if (message.type === "ping" || message.type === "get_status" || message.type === "add_download") {
    return sendNativeCommand(message);
  }
  if (message.type === "get_settings") {
    return getSettings();
  }
  if (message.type === "set_settings") {
    return api.storage.local.set(message.settings || {}).then(() => getSettings());
  }
  return Promise.resolve({ ok: false, error: "Unsupported message type." });
});
