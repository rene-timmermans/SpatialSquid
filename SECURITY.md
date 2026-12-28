# Security

## Report a vulnerability

Please do not open a public issue. Use **Report a vulnerability** on the
[Security tab](https://github.com/rene-timmermans/SpatialSquid/security/advisories/new).
Describe the version, the steps and the file that causes the problem.

Only the [latest release](https://github.com/rene-timmermans/SpatialSquid/releases/latest) receives fixes.

## Check a download

Every release carries a signed statement of the workflow and commit that built it:

```sh
gh attestation verify FILE --repo rene-timmermans/SpatialSquid
```

`SHA256SUMS` in each release detects damaged downloads: `sha256sum --ignore-missing -c SHA256SUMS`.

## Good to know

- SOFA files are untrusted. libmysofa reads them, in this application and again in PipeWire. Keep it up to date.
- The application makes no network connections. **Find Profiles Online** opens your web browser.
- The sound filter runs as a service of your own user, without administrator rights.
