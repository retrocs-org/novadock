### Features

- Export and import dock profiles from Preferences, with a preview of the theme, tiles and missing components. Exports omit plugin options, Notes and hooks.
- Start Here guides classic Workbench users through installation, upgrades and troubleshooting. Downloads identifies saved release information, and Marketplace makes setup and requirements easier to scan.

### Enhancements

- Plugin Health lists enabled plugins and their live status in Preferences, with shortcuts to settings and retrying failed launches. The status snapshot loads in the background and the window stays responsive if the dock stalls.
- Downloads explains what a 0.6 upgrade preserves and how to retry an interrupted installation using the same drawers.
- Profile import has a scrollable preview and can remap moved volume and drawer paths. Save a copy of the current profile from the dock menu.
- Failed plugin launches offer a manual retry. AmiNotis tiles explain how to reconnect to a stopped or outdated companion service.
- Installer guidance explains how to retry at the same custom paths.
- Start Here explains companion services, HTTPS download workarounds and archive extraction.
- The Aminet submission preview shows the short description for review.
- The website's fallback catalogue includes the published 0.6 release.

### Bugs

- Restore ARexx LIST STEM variable updates on AmigaOS 3.2.
- Ignore late packets from a removed plugin when switching back to a profile and wait for its old process before starting a replacement.
- Restart the dock safely when a profile assigns an existing plugin ID to a different executable, so it cannot inherit the previous tile's telemetry.
