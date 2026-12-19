#!/usr/bin/env python3
"""Puts Nestalis's web site together from the two web builds (see apps/web/README.md).

    python3 apps/web/make-site.py --mt build-mt/apps/gui --st build-st/apps/gui --out site
    python3 apps/web/make-site.py ... --single build-single/apps/gui/Nestalis.js --single-out Nestalis-web.html

The site (static files, for any web server):
    index.html, manifest.webmanifest, sw.js, assets/    the page, the installable app, offline
    app/mt/   the program using every core (when the page is cross-origin isolated)
    app/st/   the same program on one core (any other case)
    Nestalis.wasm.gz (a third of the size; the page unpacks it itself, on any server), and the
    settings for Apache / LiteSpeed (.htaccess), Netlify / Cloudflare Pages (_headers) and nginx.
The single file (--single): everything inside one HTML page that opens with a double click.
"""
import argparse, base64, gzip, hashlib, json, os, re, shutil, sys

HERE = os.path.dirname (os.path.abspath (__file__))
ROOT = os.path.dirname (os.path.dirname (HERE))


def version ():
    text = open (os.path.join (ROOT, 'CMakeLists.txt'), encoding='utf-8').read ()
    return re.search (r'project\(Nestalis VERSION ([0-9.]+)', text).group (1)


def fill (template, values):
    for k, v in values.items ():
        template = template.replace ('@' + k + '@', v)
    return template


def compress (path):
    """path.gz next to it: the page fetches it and unpacks it itself (any server will do)."""
    with open (path, 'rb') as f, gzip.open (path + '.gz', 'wb', compresslevel=9) as out:
        shutil.copyfileobj (f, out)


HTACCESS = r'''# Nestalis on Apache or LiteSpeed (Hostinger and most shared hosting): the headers that let
# it use every core, the right types, and the program kept by the browser (its address carries the
# version). Nothing else is needed: the page unpacks Nestalis.wasm.gz itself. Without these lines
# it works too (the page's service worker gives it the headers), only the first visit opens twice.
<IfModule mod_headers.c>
  Header always set Cross-Origin-Opener-Policy "same-origin"
  Header always set Cross-Origin-Embedder-Policy "require-corp"
  Header always set Cross-Origin-Resource-Policy "same-origin"
  <FilesMatch "\.(wasm|js|gz)$">
    Header set Cache-Control "public, max-age=31536000, immutable"
  </FilesMatch>
  <FilesMatch "^(index\.html|sw\.js|manifest\.webmanifest)$">
    Header set Cache-Control "no-cache"
  </FilesMatch>
</IfModule>
AddType application/wasm .wasm
AddType application/manifest+json .webmanifest
DirectoryIndex index.html
'''

HEADERS = '''# Nestalis on Netlify or Cloudflare Pages: the headers that let it use every core, and the
# program kept by the browser (its address carries the version).
/*
  Cross-Origin-Opener-Policy: same-origin
  Cross-Origin-Embedder-Policy: require-corp
  Cross-Origin-Resource-Policy: same-origin
/app/*
  Cache-Control: public, max-age=31536000, immutable
/index.html
  Cache-Control: no-cache
/sw.js
  Cache-Control: no-cache
'''

NGINX = '''# Nestalis on nginx: inside the server { } of the site (root pointing at these files).
# The page unpacks Nestalis.wasm.gz itself: no compression settings are needed.
location / {
    add_header Cross-Origin-Opener-Policy "same-origin" always;
    add_header Cross-Origin-Embedder-Policy "require-corp" always;
    add_header Cross-Origin-Resource-Policy "same-origin" always;
    add_header Cache-Control "no-cache";
}
location /app/ {
    add_header Cross-Origin-Opener-Policy "same-origin" always;
    add_header Cross-Origin-Embedder-Policy "require-corp" always;
    add_header Cross-Origin-Resource-Policy "same-origin" always;
    add_header Cache-Control "public, max-age=31536000, immutable";
}
location = /manifest.webmanifest {
    types { } default_type application/manifest+json;
    add_header Cross-Origin-Resource-Policy "same-origin" always;
    add_header Cache-Control "no-cache";
}
# .wasm is application/wasm in the mime.types of nginx 1.21 and later.
'''

README = '''Nestalis {version} para la web · for the web
=============================================

Archivos estáticos: se suben tal cual a cualquier alojamiento web. El servidor no calcula nada:
todo se hace en el navegador de cada persona. No hace falta configurar nada en el servidor.

Subirlo (Hostinger u otro alojamiento con panel)
------------------------------------------------
1. Activa HTTPS (el certificado SSL gratuito del panel): sin él el navegador no deja instalar
   la aplicación, trabajar sin internet ni usar varios núcleos.
2. Si quieres app.nestalis.com, crea el subdominio en el panel: tendrá su propia carpeta.
3. Abre el administrador de archivos en esa carpeta, sube Nestalis-web.zip y extráelo. Mueve el
   contenido de la carpeta Nestalis-web a la carpeta del sitio, de modo que index.html quede
   en ella directamente (no dentro de Nestalis-web).
4. Borra lo que el alojamiento pone de inicio (default.php, index.php…): si no, se abre eso.
5. Comprueba que .htaccess está (es un archivo oculto: el administrador tiene una opción para
   ver los ocultos). Abre la dirección: mientras carga, la página dice «Anidado con los N
   núcleos del procesador» cuando usa todos.

Qué hace cada cosa
------------------
- Varios núcleos: el anidado usa todos si el servidor envía las cabeceras
  Cross-Origin-Opener-Policy y Cross-Origin-Embedder-Policy: .htaccess las pone en Apache y
  LiteSpeed (Hostinger y la mayoría), _headers en Netlify y Cloudflare Pages, y
  nginx.conf.example en nginx. Donde no se puede (GitHub Pages…), las pone la propia página
  (su "service worker"); solo la primera visita se abre dos veces.
- Tamaño: el programa va comprimido (Nestalis.wasm.gz, unos 13 MB en vez de 40) y la página lo
  descomprime ella misma, en cualquier servidor.
- Sin internet e instalable: tras la primera visita abre al momento, también sin conexión.
  En Chrome y Edge se puede instalar como una aplicación (Ayuda › Instalar Nestalis), y
  entonces abre los .nestalis, .dxf y .svg del ordenador con doble clic.
- Actualizar: basta con subir la versión nueva encima; quien la tenga abierta ve un aviso.

Licencias: LICENSE.txt (Nestalis, MIT) y THIRD_PARTY_NOTICES.md (lo que usa); deben ir con el sitio.

Para probarlo en tu ordenador (con Python):   python3 serve.py   y abre http://localhost:8000

Static files for any web host, no server settings needed: put the contents of this folder
(index.html at the top) in the site's folder, with HTTPS on, and remove the host's default
index page. .htaccess (Apache, LiteSpeed), _headers (Netlify, Cloudflare Pages) and
nginx.conf.example let the nesting use every core; elsewhere the page manages by itself.
Test locally with:   python3 serve.py   then open http://localhost:8000
'''

SERVE = r'''#!/usr/bin/env python3
"""Nestalis on this computer: http://localhost:8000 (with the headers for every core)."""
import http.server, os, sys

class Handler (http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map,
                      '.wasm': 'application/wasm', '.webmanifest': 'application/manifest+json', '.js': 'text/javascript'}
    def end_headers (self):
        self.send_header ('Cross-Origin-Opener-Policy', 'same-origin')
        self.send_header ('Cross-Origin-Embedder-Policy', 'require-corp')
        self.send_header ('Cross-Origin-Resource-Policy', 'same-origin')
        self.send_header ('Cache-Control', 'no-cache')
        super ().end_headers ()

os.chdir (os.path.dirname (os.path.abspath (__file__)))
port = int (sys.argv[1]) if len (sys.argv) > 1 else 8000
print ('Nestalis: http://localhost:%d  (Ctrl+C to stop)' % port)
http.server.ThreadingHTTPServer (('127.0.0.1', port), Handler).serve_forever ()
'''


def data_uri (path, mime='image/png'):
    return 'data:%s;base64,%s' % (mime, base64.b64encode (open (path, 'rb').read ()).decode ())


def site (args):
    out = args.out
    os.makedirs (out, exist_ok=True)
    for entry in os.listdir (out): # emptied, not removed (a server may be serving it)
        path = os.path.join (out, entry)
        shutil.rmtree (path) if os.path.isdir (path) else os.remove (path)
    digest = hashlib.sha256 ()
    sizes = {}
    for kind, src in (('mt', args.mt), ('st', args.st)):
        d = os.path.join (out, 'app', kind)
        os.makedirs (d)
        for name in ('Nestalis.js', 'Nestalis.wasm', 'qtloader.js'):
            shutil.copy (os.path.join (src, name), d)
            digest.update (open (os.path.join (d, name), 'rb').read ())
        sizes[kind] = os.path.getsize (os.path.join (d, 'Nestalis.wasm'))
    build = version () + '-' + digest.hexdigest ()[:10]
    shutil.copytree (os.path.join (HERE, 'icons'), os.path.join (out, 'assets')) # not icons/: Apache often keeps that name for its own
    page = open (os.path.join (HERE, 'index.html'), encoding='utf-8').read ()
    values = {'BUILD': build, 'SINGLE': 'false', 'SIZE_MT': str (sizes['mt']), 'SIZE_ST': str (sizes['st']),
              'ICON32': 'assets/icon-32.png', 'ICON192': 'assets/icon-192.png', 'INLINE': ''}
    open (os.path.join (out, 'index.html'), 'w', encoding='utf-8').write (fill (page, values))
    open (os.path.join (out, 'sw.js'), 'w', encoding='utf-8').write (fill (open (os.path.join (HERE, 'sw.js'), encoding='utf-8').read (), values))
    shutil.copy (os.path.join (HERE, 'manifest.webmanifest'), out)
    open (os.path.join (out, '.htaccess'), 'w').write (HTACCESS)
    open (os.path.join (out, '_headers'), 'w').write (HEADERS)
    open (os.path.join (out, 'nginx.conf.example'), 'w').write (NGINX)
    open (os.path.join (out, 'LEEME.txt'), 'w', encoding='utf-8').write (README.format (version=version ()))
    open (os.path.join (out, 'serve.py'), 'w').write (SERVE)
    shutil.copy (os.path.join (ROOT, 'LICENSE'), os.path.join (out, 'LICENSE.txt')) # Nestalis's, and those of what it uses
    shutil.copy (os.path.join (ROOT, 'THIRD_PARTY_NOTICES.md'), out)
    if not args.fast:
        for kind in ('mt', 'st'):
            compress (os.path.join (out, 'app', kind, 'Nestalis.wasm'))
    print ('site:', out, 'build', build, sizes)


def single (args):
    page = open (os.path.join (HERE, 'index.html'), encoding='utf-8').read ()
    # No manifest, no worker: a page opened from a file is not an installable app.
    page = re.sub (r'<link rel="manifest"[^>]*>\n', '', page)
    page = re.sub (r'<link rel="apple-touch-icon"[^>]*>\n', '', page)
    page = re.sub (r'<link rel="icon" type="image/png" sizes="192x192"[^>]*>\n', '', page)
    page = re.sub (r'<meta property="og:image"[^>]*>\n', '', page)
    js = open (args.single, encoding='utf-8').read ()
    loader = open (os.path.join (os.path.dirname (args.single), 'qtloader.js'), encoding='utf-8').read ()
    esc = lambda s: s.replace ('</script', '<\\/script')
    inline = '<script>\n' + esc (loader) + '\n</script>\n<script>\n' + esc (js) + '\n</script>'
    # The program's scripts go before the page's own (it calls them straight away).
    values = {'BUILD': version () + '-single', 'SINGLE': 'true', 'SIZE_MT': '0', 'SIZE_ST': '0',
              'ICON32': data_uri (os.path.join (HERE, 'icons', 'icon-32.png')),
              'ICON192': data_uri (os.path.join (HERE, 'icons', 'icon-192.png')), 'INLINE': ''}
    page = fill (page, values)
    page = page.replace ("<script>\n'use strict';", inline + "\n<script>\n'use strict';", 1)
    open (args.single_out, 'w', encoding='utf-8').write (page)
    print ('single page:', args.single_out, os.path.getsize (args.single_out) // 1048576, 'MB')


if __name__ == '__main__':
    p = argparse.ArgumentParser (description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument ('--mt', help='build folder (apps/gui) of the build with threads')
    p.add_argument ('--st', help='build folder (apps/gui) of the build without threads')
    p.add_argument ('--out', help='the site folder to make')
    p.add_argument ('--single', help='Nestalis.js linked with -sSINGLE_FILE=1 (one-thread build)')
    p.add_argument ('--single-out', default='Nestalis-web.html')
    p.add_argument ('--fast', action='store_true', help='no Nestalis.wasm.gz (for trying it out: the page takes Nestalis.wasm)')
    a = p.parse_args ()
    if a.out:
        site (a)
    if a.single:
        single (a)
