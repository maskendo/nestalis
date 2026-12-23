# Nestalis

**Programa libre de anidado y corte para talleres que cortan chapa, madera, plástico o textil.**

Nestalis coloca tus piezas en las chapas con el menor desperdicio posible, planifica el corte, lo muestra en una simulación, escribe el programa para tu máquina e imprime los documentos que necesita el taller. Funciona en Windows, Linux y en el navegador, en cinco idiomas, y es software libre: gratis, para todos, para siempre.

[![Compilación](https://github.com/maskendo/nestalis/actions/workflows/build.yml/badge.svg)](https://github.com/maskendo/nestalis/actions/workflows/build.yml) [![Última versión](https://img.shields.io/github/v/release/maskendo/nestalis)](https://github.com/maskendo/nestalis/releases/latest) [![Licencia MIT](https://img.shields.io/badge/licencia-MIT-blue)](../LICENSE)

*Read in English: [README.md](../README.md).*

![Nestalis: un trabajo anidado en cinco chapas](images/nestalis-es.png)

## Descargar

- **Windows:** `Nestalis.exe`, un solo archivo, sin instalar nada.
- **Linux:** `Nestalis-x86_64.AppImage`, un solo archivo (`chmod +x` y doble clic).
- **En el navegador:** <https://maskendo.github.io/nestalis/>, sin instalar nada, pensado para ordenador, tablet y móvil (el programa de escritorio entero también está, como versión clásica). Tus dibujos no salen de tu equipo y, tras la primera visita, funciona sin internet.

Todo está en la [página de versiones](https://github.com/maskendo/nestalis/releases/latest).

## Qué hace

**Piezas.** Archivos SVG y DXF, una biblioteca de 40 formas paramétricas, un editor de dibujo, piezas plegadas con su desarrollo exacto, texto, imágenes y listas de piezas de tu ERP. Revisa cada pieza por si algo puede no cortarse bien.

**Anidado.** Anidado de forma real en una o varias chapas, con giros, separaciones y márgenes, piezas dentro de los huecos de otras, piezas urgentes y de relleno, zonas libres y una optimización que usa todos los núcleos. Automático o a mano, con tu almacén de chapas y retales.

**El corte.** Orden de corte, entradas y salidas, sangría, microuniones, corte en línea común y del esqueleto, grabado, protección del cabezal frente a piezas que vuelcan, y tiempo y coste por chapa. Una simulación reproduce todo el trabajo para láser, plasma, oxicorte, agua, fresadora o cuchilla.

**A la máquina.** 15 postprocesadores incluidos (ISO, Fanuc, Sinumerik, Hypertherm, GRBL, LinuxCNC, Mach3/4…) y los tuyos, aprendidos de un programa que tu máquina ya ejecuta o de su manual. Envía los programas a la carpeta de la máquina o conéctate a ella directamente, y lee cualquier programa CNC en el visor.

**Para el taller.** Presupuestos, hojas de taller, etiquetas, planos de piezas, hojas de plegado para la plegadora, datos del trabajo para la trazabilidad y un registro de lo cortado.

**En todas partes.** Español, inglés, alemán, francés y chino. Línea de órdenes para trabajos por lotes. Un motor que puedes usar en tu propio software.

## Documentación

- [Manual de usuario](MANUAL.es.md) (también dentro del programa: **F1**) · [in English](MANUAL.md)
- [Documentación completa](DOCUMENTACION.md): cada función, el motor, las opciones de compilación · [in English](DOCUMENTATION.md)
- [Postprocesadores](POSTPROCESSORS.md) · [Lector de manuales con IA](AI.md) · [La versión web](../apps/webui/README.md) ([clásica](../apps/web/README.md)) · [Novedades](../CHANGELOG.md)

## Compilar

```bash
git clone https://github.com/maskendo/nestalis.git && cd nestalis
cmake -B build -S .
cmake --build build -j
ctest --test-dir build
```

Necesita un compilador de C++20 y, para la aplicación, Qt 6 o Qt 5.15. La [documentación completa](DOCUMENTACION.md) tiene los detalles de cada sistema.

El proyecto tiene dos partes: **el motor** (`include/`, `src/`), una biblioteca C++20 sin dependencias de interfaz, y **la aplicación** (`apps/gui/`), un programa Qt que también funciona en el navegador (`apps/web/`), y **la interfaz web** (`apps/webui/`), pensada para navegadores y móviles sobre el motor compilado a WebAssembly (`apps/webengine/`).

## Participar

Los avisos de problemas, las ideas, las traducciones y el código son bienvenidos: mira [CONTRIBUTING.md](../CONTRIBUTING.md) y el [código de conducta](../CODE_OF_CONDUCT.md). Problemas de seguridad: [SECURITY.md](../SECURITY.md).

## Apoyar a Nestalis

Nestalis es gratuito y lo seguirá siendo: sin versión de pago, sin anuncios, sin cuentas. Si te resulta útil a ti o a tu taller, puedes ayudar a que crezca desde *Ayuda › Apoyar a Nestalis* o con el botón **Sponsor** de este repositorio. Contárselo a otros talleres ayuda igual.

## Licencia

[MIT](../LICENSE). Los componentes que usa y sus licencias están en [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md).
