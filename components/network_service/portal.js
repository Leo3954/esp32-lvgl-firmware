const byId = id => document.getElementById(id);
const networks = byId('networks');
const ssid = byId('ssid');
const password = byId('password');
const statusLabel = byId('status');
const token = byId('token');
const scan = byId('scan');

networks.addEventListener('change', () => {
    if (networks.value) ssid.value = networks.value;
    byId('manual').hidden = Boolean(networks.value);
});
byId('eye').addEventListener('click', event => {
    const show = password.type === 'password';
    password.type = show ? 'text' : 'password';
    event.currentTarget.setAttribute('aria-pressed', String(show));
    event.currentTarget.setAttribute('aria-label', show ? '隐藏密码' : '显示密码');
    byId('slash').style.display = show ? 'none' : '';
});

async function refresh() {
    try {
        const response = await fetch('/networks', {cache: 'no-store'});
        if (!response.ok) throw new Error('scan unavailable');
        const data = await response.json();
        token.value = data.token;
        byId('connect').disabled = false;
        scan.disabled = data.busy;
        if (data.busy) {
            statusLabel.textContent = '正在搜索附近的 Wi-Fi…';
            setTimeout(refresh, 800);
            return;
        }
        const selected = networks.value;
        networks.replaceChildren(new Option('手动输入 / Hidden network', ''));
        for (const item of data.networks) {
            networks.add(new Option(`${item.ssid}  (${item.rssi} dBm${item.secured ? '' : ', open'})`, item.ssid));
        }
        if (data.networks.some(item => item.ssid === selected)) networks.value = selected;
        else byId('manual').hidden = false;
        statusLabel.textContent = data.networks.length ? `${data.networks.length} 个可用的 Wi-Fi` : '没有搜索到网络，可以手动输入。';
    } catch {
        scan.disabled = false;
        statusLabel.textContent = '搜索暂不可用，请刷新。';
    }
}

scan.addEventListener('click', async () => {
    scan.disabled = true;
    try {
        const response = await fetch('/scan', {method: 'POST', headers: {'X-Setup-Token': token.value}});
        if (!response.ok) throw new Error('scan unavailable');
        setTimeout(refresh, 450);
    } catch {
        scan.disabled = false;
        statusLabel.textContent = '请稍后再刷新。';
    }
});
refresh();
