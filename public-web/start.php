<?php
require_once __DIR__ . '/includes/layout.php';
site_header('Start Here', 'Start Here', 'Install, upgrade or troubleshoot NovaDock on classic Workbench.');
?>
<!-- content -->
<h1>Start Here</h1>
<p>NovaDock runs on AmigaOS 3.0 or later with a 68000 or better. The graphical installer requires Installer 42 or later.</p>
<p><a href="#install">First install</a> &middot; <a href="#upgrade">Upgrade</a> &middot; <a href="#troubleshoot">Troubleshoot</a> &middot; <a href="#companions">Companion services</a></p>

<h2 id="install">First install</h2>
<ol>
<li><a href="get.php">Download the LHA</a> and unpack it into a temporary drawer.</li>
<li>Open the unpacked NovaDock drawer and double-click <b>Install</b>. If you prefer the Shell installer, open a Shell in the drawer and run <code>Execute install.amiga</code>.</li>
<li>Launch NovaDock from the application drawer you selected. Open <b>NovaDockPrefs</b> to adjust your layout or add plugins.</li>
</ol>

<h2 id="upgrade">Upgrade an existing installation</h2>
<ol>
<li>Back up your saved settings, Notes, and any plugins or themes you imported. Note your custom installation paths.</li>
<li>Unpack the new LHA into a fresh drawer and run <b>Install</b>. Choose the update option and check the paths against your existing installation.</li>
<li>Start NovaDock and check your settings and imported components before discarding the backup.</li>
</ol>

<h2 id="troubleshoot">Troubleshoot</h2>
<ul>
<li><b>The download fails over HTTPS.</b> Download on another computer and copy the LHA to your Amiga. Compare its SHA-256 with the checksum on Downloads before extracting.</li>
<li><b>The archive does not unpack.</b> Check free space and the checksum, then use an LhA extractor that supports the archive. Extract into a fresh drawer before retrying.</li>
<li><b>Install does not open.</b> Check for Installer 42 or later, or use the Shell command above. Unpack the full archive before running either installer.</li>
<li><b>A plugin is unavailable.</b> Check its requirements in the <a href="marketplace.php#plugins">plugin directory</a>. Some integrations require a separately installed service.</li>
<li><b>Settings look wrong after an upgrade.</b> In Preferences, open <b>Diagnostics</b> and choose <b>Recover settings</b> to review available backups.</li>
</ul>
<h2 id="companions">Companion services</h2>
<ul>
<li><b>HASS</b> uses <a href="https://github.com/retrocs-org/amihass">AmiHASS</a>. Start the service and verify the connection in AmiHASSPrefs. Then open the HASS tile to check whether rooms and devices appear.</li>
<li><b>AMINOTIS</b> uses <a href="https://aminotis.retrocs.org">AmiNotis</a>. Start the service and open the AMINOTIS tile. Its inbox appears when the tile connects.</li>
</ul>
<p><a href="support.php">Get more help</a></p>
<!-- /content -->
<?php site_footer(); ?>
