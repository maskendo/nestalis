#!/usr/bin/env python3
"""One page that opens with a double click (no server): the script, with the WebAssembly inside
it (built with -DNESTALIS_WEB_SINGLE_FILE=ON), put inside the page.

    make-single-page.py <build>/nestalis_web.js <out>.html
"""
import sys

PAGE = """<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Nestalis web (prueba)</title>
<style>
  html, body { margin: 0; height: 100%; background: #10141c; overflow: hidden; }
  #screen { position: absolute; inset: 0; }
  #wait { position: absolute; inset: 0; display: flex; align-items: center; justify-content: center;
          color: #c8d2e0; font: 16px system-ui, sans-serif; }
</style>
</head>
<body>
<div id="screen"></div>
<div id="wait">Cargando Nestalis…</div>
<script>
__SCRIPT__
</script>
<script>
  // Qt for WebAssembly, started without its loader: the WebAssembly is already in the page.
  const screen = document.getElementById ('screen');
  createQtAppInstance ({
    preRun: [function (module) {
      module.qtContainerElements = [screen];
      module.qtFontDpi = 96;
    }],
    print: (text) => console.log (text),
    printErr: (text) => console.warn (text),
    setStatus: (text) => { if (text.startsWith ('Running')) document.getElementById ('wait').remove (); },
  }).then (() => { const w = document.getElementById ('wait'); if (w) w.remove (); });
</script>
</body>
</html>
"""

script = open (sys.argv[1], encoding="utf-8").read ()
open (sys.argv[2], "w", encoding="utf-8").write (PAGE.replace ("__SCRIPT__", script.replace ("</script", "<\\/script")))
