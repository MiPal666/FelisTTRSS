#!/usr/bin/env python3
"""Loopback-only HTTPS fixture for the untrusted-certificate rejection test.

No system trust changes. Use ONLY disposable credentials in the client.
The server prints request counts, never request bodies, URLs or headers.
The ephemeral certificate and private key disappear on normal exit.
"""
import http.server
import pathlib
import ssl
import subprocess
import tempfile


class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_args):
        pass

    def do_POST(self):
        print("FAIL: HTTP POST reached the untrusted TLS endpoint", flush=True)
        self.send_response(403)
        self.send_header("Content-Length", "0")
        self.end_headers()

    def do_GET(self):
        print("Unexpected HTTP GET reached the endpoint", flush=True)
        self.send_response(403)
        self.send_header("Content-Length", "0")
        self.end_headers()


def main():
    with tempfile.TemporaryDirectory(prefix="felisttrss-tls-test-") as directory:
        root = pathlib.Path(directory)
        config = root / "openssl.cnf"
        config.write_text(
            "[req]\nprompt=no\ndistinguished_name=dn\nx509_extensions=ext\n"
            "[dn]\nCN=127.0.0.1\n"
            "[ext]\nsubjectAltName=IP:127.0.0.1\n"
            "basicConstraints=critical,CA:FALSE\n"
            "keyUsage=critical,digitalSignature,keyEncipherment\n"
            "extendedKeyUsage=serverAuth\n",
            encoding="ascii",
        )
        cert, key = root / "cert.pem", root / "key.pem"
        subprocess.run(
            ["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes",
             "-days", "1", "-config", str(config), "-keyout", str(key),
             "-out", str(cert)],
            check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        )
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(str(cert), str(key))
        with http.server.HTTPServer(("127.0.0.1", 18443), Handler) as server:
            server.socket = context.wrap_socket(server.socket, server_side=True)
            print("READY: https://127.0.0.1:18443 (untrusted self-signed certificate)", flush=True)
            print("Expected: client TLS error; no HTTP POST. Ctrl+C to stop.", flush=True)
            try:
                server.serve_forever()
            except KeyboardInterrupt:
                pass


if __name__ == "__main__":
    main()
