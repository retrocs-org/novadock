### Features

- Rebuilt the Aminet browser with sortable filename, size and upload date columns, a details sidebar and a separate Readme window. Search and browse while a file downloads.
- Queue multiple Aminet downloads and track progress for each file. Completed rows stay at 100% until NovaDock restarts. Select a row for its source URL, destination and Readme, or use its icons to open the saved file or drawer. ZIP and LhA files can open in a read-only contents window.
- The larger Aminet dock icon switches to a download display with the active file's percentage. The badge counts files waiting to download, and NovaDock can send a notification when a download completes or fails.
- Preferences > Tools downloads and installs the downloader, LhA, UnZip and AmiSSL individually or together. It shows per-tool progress and the installed version when available. Downloads are enabled when Aminet is reachable. AmiSSL setup opens its own installer on supported systems.
- Screenshot can capture a Workbench window or a dragged desktop area using the tile's right-click menu.
- Archive tools in Preferences can download and configure Zip, UnRAR, UnARJ, UnLZX, Tar and gzip. The installer discovers existing copies in the system command drawers. Zip creates ZIP files, while UnZip extracts them.

### Enhancements

- NovaDock's installer preselects compatible downloaders, LhA and UnZip found in the system command drawers. Preferences > Tools shows their paths and lets you choose different executables. Managed tools are stored with NovaDock and shared by features such as Aminet, Weather and Archive.
- Set a shared Download Path in General preferences. It defaults to RAM: and Aminet can use a different drawer for the session. The Download Path and Dock hot key fields take up less space.
- Fresh installs enable AmiNotis alert forwarding when its service is running.

### Bugs

- Discard desktop snapshots when the dock moves to keep old edge pixels out of the new dock frame.
- Preserve classic Workbench icon artwork when scaling icons in the dock.
- Compose live tile updates off screen to reduce flicker during CPU and other meter refreshes.
