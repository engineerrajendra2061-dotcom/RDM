const api = typeof browser !== "undefined" ? browser : chrome;

function setBadge(text, ok) {
  const badge = document.getElementById("hostBadge");
  badge.textContent = text;
  badge.className = "badge " + (ok === true ? "ok" : ok === false ? "err" : "");
}

async function refreshState() {
  const settings = await api.runtime.sendMessage({ type: "get_settings" });
  document.getElementById("interceptToggle").checked = Boolean(settings && settings.interceptDownloads);

  const ping = await api.runtime.sendMessage({ type: "ping" });
  const statsLine = document.getElementById("statsLine");
  if (!ping || !ping.ok) {
    setBadge("Disconnected", false);
    statsLine.textContent = (ping && ping.error) ? ping.error : "Native Messaging host unavailable.";
    return;
  }

  const running = Boolean(ping.data && ping.data.rdm_running);
  if (running) {
    setBadge("Connected", true);
    const status = await api.runtime.sendMessage({ type: "get_status" });
    if (status && status.ok && status.data) {
      statsLine.textContent = `Active: ${status.data.active_count || 0} • Queued: ${status.data.queued_count || 0} • Completed: ${status.data.completed_count || 0}`;
    } else {
      statsLine.textContent = "RDM desktop app connected.";
    }
  } else {
    setBadge("Host Ready", true);
    statsLine.textContent = "Native host installed (RDM will auto-launch on download).";
  }
}

document.getElementById("interceptToggle").addEventListener("change", async (e) => {
  await api.runtime.sendMessage({
    type: "set_settings",
    settings: { interceptDownloads: e.target.checked }
  });
});

document.getElementById("sendBtn").addEventListener("click", async () => {
  const url = document.getElementById("urlInput").value.trim();
  const feedback = document.getElementById("feedback");
  if (!url) {
    feedback.textContent = "Enter an http:// or https:// URL.";
    return;
  }
  feedback.textContent = "Sending to RDM…";
  const resp = await api.runtime.sendMessage({
    type: "add_download",
    url,
    start_immediately: true
  });
  if (resp && resp.ok) {
    feedback.textContent = "Added to RDM queue.";
    document.getElementById("urlInput").value = "";
    refreshState();
  } else {
    feedback.textContent = (resp && resp.error) ? resp.error : "Failed to contact RDM.";
  }
});

document.addEventListener("DOMContentLoaded", refreshState);
