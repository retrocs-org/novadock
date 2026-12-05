# AMINET plugin

Click **AMINET** to open its native browser window. It needs a running TCP/IP
stack with `bsdsocket.library`. Browsing uses NovaDock’s native HTTP client.
The first opening loads recent uploads. Networking runs in separate processes,
so the dock and browser controls remain responsive during a transfer.

## Browse and search

- **Recent** lists recent uploads. Previous and Next move through result pages.
- Select a category and then a subcategory to list its packages.
- Enter at least two characters and press Return or **Search**. Click a column
  heading to sort the current page by filename, size or upload date.
- Select a package for its description. **Readme** in the sidebar opens its
  text in a separate window.
- **Download** queues the selected package. **Download Directory**
  chooses a destination for subsequent downloads during this session.
  Downloads use the tool selected in **Preferences > Tools**. The built-in
  HTTP client handles package downloads when no external tool is available.
  The queue shows file progress when the downloader reports a total size.
  The dock icon shows the active file’s percentage. The badge counts files
  waiting to download.

Existing destination files are never overwritten. A transfer is staged beside
its destination and committed by rename only after the declared size is
received. A Workbench project icon is added when icon.library is available.
Downloaded archives and installers are never executed automatically.

## Settings and limits

Set **Download Path** under **NovaDock Preferences > General**.
The default is `RAM:`; choose a disk drawer to retain packages after a reboot.
The bottom panel shows the filename and progress. Selecting a row highlights it
and shows its full source URL, destination path and status in the sidebar. The
sidebar’s **Readme** button opens the selected download’s Readme. Use the arrow
scrollbar to see earlier rows.
On completed rows, the drawer icon opens the Workbench drawer. The file icon
uses the Workbench viewer when available. ZIP and LhA files can also open a
read-only contents window using UnZip or LhA from Preferences > Tools. Saved files stay
at 100% in the panel until NovaDock restarts. Up to eight packages can be
queued at a time, including the active file. Packages transfer in order, and the queue
continues while the browser is closed and NovaDock is running. If NovaDock quits, its worker
finishes independently and removes the unclaimed temporary download.

Search, paging and readme requests use a separate worker while files download.
The browser retains its current result page for the running session, without
background polling. Metadata is limited to 256 KB and a readme to 512 displayed
lines; packages are limited to 64 MB. A listing contains at most 50 packages.
No result page is presented as current when its request fails.

The browser loads listings from `aminet.net` and downloads archives from
the FAU Aminet mirror over HTTP. HTTP does not authenticate package contents. Redirects, compressed/chunked responses, malformed headers,
oversized and incomplete downloads are rejected. DNS timing depends on the
installed TCP/IP stack. Aminet's HTML layout can change and require a parser
update. The plugin is not affiliated with Aminet.

Parsing and transport were adapted from Beam68 under its MIT licence.
The package includes `Aminet-parser-LICENSE.txt` with the original notice.

## Live FS-UAE test

Run `python3 tools/run_aminet_qa.py` from a configured source tree. The test
starts a disposable AmigaOS 3.2.3 guest with host-socket networking enabled, opens
the real Aminet browser, searches for JustName, selects the result and saves it
through the default download action. It checks the archive header, compares the
bytes with an independent HTTPS download, and tests LHA member CRCs. The package
is never installed, extracted or executed. Existing persistent guest drives are
not mounted. Network/service failures make this opt-in test fail; it is separate
from the normal offline host suite. `--no-build` uses existing native binaries.

Downloads validate the HTTP response, declared size, byte bounds and archive
magic before the staged file is committed. Final numeric transfer statistics
are reported even for files that complete between progress updates.
