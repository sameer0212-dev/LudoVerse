This folder is for the HTTPS certificate of YOUR PC (created by make_certs.bat with mkcert):
  server.pem       certificate for localhost + this PC's LAN address (safe to look at)
  server-key.pem   PRIVATE KEY - never share, e-mail or commit it
  rootCA.pem       copy of the mkcert "root CA" certificate (public part only) - this is the file the OTHER
                   laptops import to trust your certificate. Never share the file called rootCA-key.pem
                   (mkcert keeps it in its own folder; run "mkcert -CAROOT" to see where).
No certificates or keys are shipped with LudoVerse. See README.md, "Voice chat over HTTPS".
