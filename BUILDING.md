# Building FelisTTRSS

FelisTTRSS is built with the Sailfish SDK / `sfdk`.

From the project directory:

```sh
sfdk config --push no-fix-version
rm -f .sfdk/spec
sfdk build
```

For private 0.1.15 diagnostic testing the expected RPM name is:

```text
harbour-felisttrss-0.1.15-0.4.<arch>.rpm
```

Do not publish the private debug RPM. The planned public release will have
`Version: 0.1.15`, `Release: 1`, with the same article changes but no
startup/WebView diagnostics.

The application requires the Sailfish WebView components. Package dependencies
are declared in `rpm/harbour-felisttrss.yaml` and the generated spec file.
