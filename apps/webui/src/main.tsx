import '@fontsource-variable/inter/wght.css';
import './styles.css';
import './words';
import { render } from 'preact';
import { lang } from './i18n';
import { startHistory } from './history';
import { startSim } from './sim';
import { startCheck } from './check';
import { loadMyParts, startJobs } from './jobs';
import { startMachine } from './machine';
import { addFiles, fileKinds, init, running } from './state';
import { openWindow } from './ui/dialogs';
import { startView } from './view';
import { App } from './ui/App';

document.documentElement.lang = lang.value;
startView();
render(<App />, document.getElementById('app')!);
startMachine();
init().then(() => {
  startHistory();
  startJobs();
  startCheck();
});
startSim();
loadMyParts();
fileKinds.picture = (file) => openWindow({ kind: 'image', file });

// Works without the internet once opened, is installable, and gets the headers that let the
// engine use every core where the server cannot send them (public/sw.js). The first time, once the
// service worker is there, the page opens again to use them (only if nothing is being nested).
if ('serviceWorker' in navigator && isSecureContext && !import.meta.env.DEV) {
  const firstTime = !navigator.serviceWorker.controller;
  navigator.serviceWorker
    .register('./sw.js')
    .then(() => {
      if (!firstTime || crossOriginIsolated) return;
      navigator.serviceWorker.addEventListener('controllerchange', () => {
        let again = false;
        try {
          again = !sessionStorage.getItem('nestalis-isolated');
          sessionStorage.setItem('nestalis-isolated', '1');
        } catch {
          /* storage may be off */
        }
        if (again && !running.value) location.reload();
      });
    })
    .catch(() => {});
}

// Files opened with the installed app (the system's "Open with").
const launch = (window as any).launchQueue;
if (launch?.setConsumer) {
  launch.setConsumer(async (params: { files?: FileSystemFileHandle[] }) => {
    if (!params.files?.length) return;
    const files = await Promise.all(params.files.map((h) => h.getFile()));
    addFiles(files);
  });
}
