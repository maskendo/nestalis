#!/usr/bin/env python3
"""Puts the web site together: the web interface (apps/webui/dist) at the top, and the classic
version (the desktop program in the browser, made by apps/web/build-web.sh) under clasico/.

    python3 apps/webui/make-site.py --ui apps/webui/dist --classic site --out site-webui

The server settings that come with the classic site (.htaccess for Apache and LiteSpeed, _headers
for Netlify and Cloudflare Pages, nginx.conf.example), the licences and serve.py go to the top too:
they are good for the whole site.
"""
import argparse, os, shutil

TOP = ['.htaccess', '_headers', 'nginx.conf.example', 'serve.py', 'LEEME.txt', 'LICENSE.txt', 'THIRD_PARTY_NOTICES.md']
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('--ui', required=True, help='the built web interface (apps/webui/dist)')
    a.add_argument('--classic', help='the classic site (apps/web/build-web.sh), put under clasico/')
    a.add_argument('--out', required=True)
    o = a.parse_args()
    if os.path.exists(o.out):
        shutil.rmtree(o.out)
    shutil.copytree(o.ui, o.out)
    if o.classic:
        shutil.copytree(o.classic, os.path.join(o.out, 'clasico'))
        for name in TOP:
            src = os.path.join(o.classic, name)
            if os.path.exists(src):
                shutil.copy2(src, os.path.join(o.out, name))
    else:
        shutil.copy2(os.path.join(ROOT, 'LICENSE'), os.path.join(o.out, 'LICENSE.txt'))
        shutil.copy2(os.path.join(ROOT, 'THIRD_PARTY_NOTICES.md'), os.path.join(o.out, 'THIRD_PARTY_NOTICES.md'))
    print('site:', o.out)


if __name__ == '__main__':
    main()
