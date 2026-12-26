# Nestalis — documentación

*Versión en español de la documentación. La de referencia, en inglés, es [DOCUMENTATION.md](DOCUMENTATION.md); el resumen del proyecto está en el [README](README.es.md).*

**Programa libre de anidado y corte para talleres de chapa, madera, plástico y textil.** Nestalis coloca las piezas en las chapas con el menor desperdicio posible, planifica el corte, lo simula, escribe el programa para el control de tu máquina e imprime los documentos que necesita el taller. Funciona en Linux, Windows y en el navegador, en español, inglés, alemán, francés y chino, y es software libre con licencia MIT: gratis, para todos, para siempre.

Tiene dos partes:

- **El motor** (`include/`, `src/`): una librería C++20 de anidado de formas cualesquiera (polígonos de no ajuste calculados en una rejilla de enteros con Clipper2, un colocador voraz y una búsqueda chapa a chapa), planes de corte, postprocesadores y un lector de programas CNC. No depende de ninguna interfaz gráfica.
- **La aplicación de escritorio** (`apps/gui/`): un programa Qt que un taller puede usar a diario, de la lista de piezas a la máquina. El mismo programa funciona también en el navegador (`apps/web/`): se puede instalar y, una vez abierto, funciona sin internet.

**En el navegador:** el programa entero, sin instalar nada, y los dibujos no salen del ordenador. `Nestalis-web.html` se abre con doble clic; `Nestalis-web.zip` es el sitio para cualquier servidor web (usa todos los núcleos del procesador, funciona sin internet tras la primera visita y se instala como aplicación en Chrome y Edge). Cómo se compila y en qué se diferencia del escritorio: [apps/web/README.md](../apps/web/README.md).

**La interfaz web** (desde la 0.8.0, la página que se abre primero en el sitio): pensada para el navegador, la tablet y el móvil, sobre el mismo motor compilado a WebAssembly. Piezas (DXF, SVG, rectángulos y discos), chapa, anidado (nunca congela la página; *Parar* se queda con el mejor), corte (tiempo, coste, orden de corte) y el programa de la máquina, en cinco pasos; las piezas se mueven, giran y copian a mano en la chapa, el corte se simula, y el presupuesto y la hoja de taller se imprimen o se guardan en PDF. Desde la 0.10.0 también tiene biblioteca de formas, editor de piezas, textos e imágenes como piezas, la revisión de piezas, zonas libres, almacén y comparación de chapas, tablas de corte, postprocesadores propios, la comprobación del programa, etiquetas y planos de piezas. Las piezas plegadas, las vistas 3D, el visor de programas y el envío a la máquina siguen estando solo en el programa de escritorio y en la versión clásica. El programa entero de arriba sigue en el sitio como versión clásica (`clasico/`). Ver [apps/webui/README.md](../apps/webui/README.md).

![Nestalis: el trabajo de ejemplo anidado en cinco chapas](images/nestalis-es.png)

## Qué hay ahora mismo

| Parte | Estado |
|---|---|
| Lectura de SVG y DXF (`SvgParser`, `DxfImport`) | Funciona: líneas, arcos, círculos, polilíneas con curvatura, elipses, splines, textos con nombres y cantidades, capas de plegado; Z y el plano de cada entidad (arcos dibujados desde abajo, piezas en XZ o YZ) |
| NFP / IFP (`NfpEngine`) | Funciona, verificado contra un oráculo de fuerza bruta |
| Anidado (`NestingSolver`) | Funciona: varias chapas, giros, separación, margen, piezas dentro de agujeros y huecos de otras, piezas de relleno |
| Optimización (`NestingSolver`) | Funciona: búsqueda local chapa a chapa sobre el orden y los giros, en varios hilos |
| Ruta de corte (`CutPlan`) | Funciona: orden de corte, entradas rectas o en arco, salidas, bucles en esquinas vivas, ancho de corte, microuniones, sobrecorte, línea común, grabado, esqueleto, escudo del cabezal, tiempo y coste |
| Escudo del cabezal (`HeadShield`) | Funciona: qué piezas pueden volcar sobre las lamas y desplazamientos que las rodean |
| Revisión de piezas (`PartCheck`) | Funciona: agujeros, almas, ranuras y entallas más estrechos que el espesor, zonas más finas que el haz, piezas que no caben |
| 3D (`Model3D`) | Funciona: puntos en el espacio, la pieza como sólido (su contorno con el espesor de la chapa), plegada por sus líneas de plegado (ángulo, radio interior, factor K), STL y OBJ |
| Chapa plegada (`SheetMetal`) | Funciona: tolerancia de plegado, retroceso y deducción; el desarrollo de un perfil o una bandeja a partir de sus cotas (exteriores o interiores); lo que le costará a la plegadora; la plegadora (matriz en V, fuerza 1,42 · Rm · t² · L / V, pliegue más largo) y el largo, la fuerza, las alas, el tope y un orden sugerido de cada pliegue |
| Postprocesadores (`PostProcessor`) | 15 incluidos (ISO, GRBL, LinuxCNC, Mach3/4, Hypertherm, Fanuc, Sinumerik, router, ESSI, plasma EIA, MASSO, Fagor 8055, Marlin, DXF por chapa, HP-GL) y los tuyos, aprendidos de un programa (`PostLearner`) o de un manual |
| Lector de manuales (`ManualAssistant`) | Funciona: reglas en cinco idiomas y, si se le da, un modelo de lenguaje cuyas respuestas tienen que citar el manual |
| Lector de programas (`ProgramReader`) | Lee G-code, HP-GL y DXF para el visor |
| Aplicación de escritorio (`apps/gui`) | Funciona, en español, inglés, alemán, francés y chino |

## Convención del NFP

La estándar de la literatura (la misma que SVGnest):

```
outerNfp(A, B) = B ⊕ (−A) = { t : A + t solapa con B }
innerNfp(A, C) =            { t : A + t queda dentro de C }
```

`t` es la traslación que se aplica a la pieza móvil tal como está definida. Una posición es válida si **no** está en el interior de ningún `outerNfp` (estar en el borde es tocar, y está permitido) y **sí** está dentro del `innerNfp` de la chapa.

## Cómo funciona el solver

**Colocador** (`Nester::place` en `src/NestingSolver.cpp`). Dado un orden de las copias:

1. Para cada copia prueba los giros permitidos en cada chapa abierta. Primero los ángulos rectos; con «cada 45°» o «cada 15°», los demás ángulos solo si la pieza no cabe recta en ningún sitio. Una pieza inclinada solo porque así su centro de gravedad queda un pelo más a la izquierda deja huecos en cuña que nadie aprovecha.
2. Las posiciones candidatas salen de: región interior de la chapa menos los NFP de las piezas ya colocadas. Como los NFP conservan los huecos legítimos, una pieza puede ir dentro del agujero o de la concavidad de otra.
3. Se quedan las 16 posiciones (con su giro) que dejan el centro de gravedad de la pieza más a la izquierda (con solo 4, las chapas de los trabajos de prueba salían más vacías). De ellas gana la que más contorno apoya contra otras piezas o contra el borde: dar un paso a la derecha compensa si la pieza encaja justa en vez de dejar rendijas. (El contacto se mide como la superficie que cubren los vecinos de una banda fina alrededor de la pieza.)
4. Si no cabe en ninguna chapa abierta, abre una nueva.

**Búsqueda** (`NestingSolver::solve`). El primer anidado usa las copias de mayor a menor área y se muestra enseguida. Si se da un presupuesto (`NestConfig::timeLimitSec` o `maxGenerations`), se mejora **chapa a chapa**:

1. Para la chapa actual, una búsqueda local prueba variaciones del orden y los giros de las copias que quedan: meter una que se había quedado fuera, intercambiar dos que entraron, retrasar una o girarla (también a un ángulo inclinado, si están permitidos). Cada prueba solo llena esa chapa, así que es barata, y las pruebas de cada paso se evalúan en paralelo. Una prueba solo difiere del relleno actual a partir de cierta copia, así que arranca de una copia del relleno actual guardada justo antes de ella, en vez de volver a colocar todo lo anterior (mismo resultado, antes).
2. Se queda con el relleno que más mete en la chapa, con algo de preferencia por las piezas grandes (`kSizeBias`): así las primeras chapas se llevan las piezas grandes y difíciles, y las pequeñas quedan para rellenar huecos en las siguientes. Con solo área, las primeras chapas se comían todos los rellenos y las últimas quedaban con piezas que no encajan entre sí.
3. Fija esa chapa y pasa a la siguiente con lo que queda. En la última (cuando todo lo que queda cabe) busca la longitud más corta.
4. El tiempo se reparte a partes iguales entre las chapas que se calcula que faltan; la última se queda con lo que sobre. Tras cada chapa se informa del anidado completo si mejora al mejor conocido.

La versión anterior usaba un algoritmo genético sobre el orden de todas las copias a la vez. En trabajos grandes apenas mejoraba nada: cada prueba recolocaba cientos de piezas y solo contaba la última chapa. Con el ejemplo grande (486 piezas, chapa de 1000 × 600) y 20 s, la última chapa ha pasado de 561 mm a unos 410–440 mm (densidad del 73,2 % al 75–75,5 %), y en juegos de piezas aleatorias la densidad mejora entre 1 y 3 puntos.

**Qué se minimiza** (`Solution::fitness`): primero piezas sin colocar, luego número de chapas, luego la longitud ocupada en la última chapa (para dejar el mayor retal posible).

`Solution::density` es la superficie de las piezas dividida entre la superficie realmente ocupada (chapas completas más el tramo usado de la última): es el número que dice lo apretado que está el anidado.

Sin presupuesto de optimización el resultado es de una sola pasada y determinista. Con `maxGenerations` (número de pasos de la búsqueda) y una semilla también es determinista, sea cual sea el número de hilos; con límite de tiempo depende de la velocidad de la máquina.

## Descargar y compilar

[![Compilación](https://github.com/maskendo/nestalis/actions/workflows/build.yml/badge.svg)](https://github.com/maskendo/nestalis/actions/workflows/build.yml) [![Última versión](https://img.shields.io/github/v/release/maskendo/nestalis)](https://github.com/maskendo/nestalis/releases/latest)

**Descargar:** [la última versión](https://github.com/maskendo/nestalis/releases/latest) · **Usarlo en el navegador:** <https://maskendo.github.io/nestalis/>

```bash
git clone https://github.com/maskendo/nestalis.git && cd nestalis
cmake -B build -S .
cmake --build build --config Release
ctest --test-dir build -C Release
```

Para la aplicación de escritorio hace falta Qt 6 o Qt 5.15 (módulo Widgets). Indica dónde está instalado:

```bash
cmake -B build -S . -DCMAKE_PREFIX_PATH="C:/Qt/6.8.0/msvc2022_64"
```

Si no encuentra Qt, el resto del proyecto se compila igual y solo se omite la aplicación.

### Linux y Windows

Nestalis funciona igual en Linux y en Windows: el mismo código, las mismas funciones (también el puerto serie, con la API de cada sistema: termios en Linux y la de comunicaciones de Win32 en Windows).

**Linux.** En Ubuntu, Debian o Mint:

```bash
sudo apt install build-essential cmake ninja-build qtbase5-dev qtbase5-dev-tools zlib1g-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/apps/gui/Nestalis
sudo cmake --install build      # opcional: programa, icono y entrada en el menú de aplicaciones
```

En Fedora: `sudo dnf install gcc-c++ cmake ninja-build qt5-qtbase-devel zlib-devel`. La IA local (`-DNESTALIS_AI=ON`, por defecto) descarga y compila [llama.cpp](https://github.com/ggml-org/llama.cpp) (MIT) para el procesador; con `-DNESTALIS_LLAMA_SOURCE=/ruta/llama.cpp` usa una copia que ya tengas. Para usar el puerto serie (GRBL o DNC), el usuario tiene que estar en el grupo `dialout` (`sudo usermod -aG dialout $USER`); si no, Nestalis lo dice al conectar. Los puertos que salen son los USB (`/dev/ttyUSB*`, `/dev/ttyACM*`) y los RS-232 de la placa que tienen hardware detrás (`/dev/ttyS*`).

**AppImage** (un solo fichero que funciona en cualquier Linux reciente, con su Qt dentro): `packaging/linux/make-appimage.sh build dist` con [appimagetool](https://github.com/AppImage/appimagetool) en el `PATH`. Se ejecuta con `chmod +x Nestalis-x86_64.AppImage` y doble clic. El que se entrega se ha hecho en Ubuntu 24.04: necesita glibc 2.39 o más nueva (Ubuntu 24.04, Debian 13, Fedora 40, Mint 22 y posteriores).

**Windows.** Con Visual Studio y Qt 5.15 o 6 (`-DCMAKE_PREFIX_PATH`), o con MinGW. El `.exe` que se entrega se compila con MinGW y Qt estático: un solo fichero, sin DLL.

**Integración continua.** `.github/workflows/build.yml` compila y pasa los tests en Linux y en Windows en cada cambio, y deja como artefactos el AppImage y la carpeta de Windows con su Qt.

Opciones de CMake:

| Opción | Por defecto | Para qué |
|---|---|---|
| `NESTALIS_BUILD_GUI` | `ON` | Compilar la aplicación Qt |
| `NESTALIS_BUILD_SHARED` | `ON` | `ON` = `nestalis.dll`; `OFF` = librería estática (ejecutable único) |
| `NESTALIS_BUILD_TESTS` | `ON` | Compilar los tests |

Doxygen e ImageMagick son opcionales.

## Aplicación de escritorio

La ventana se lee de izquierda a derecha, sigue el orden del trabajo y cabe en una pantalla (desde 1440 × 900 no hay que hacer scroll). Cada bloque lleva un número:

| Zona | Bloque | Qué se hace |
|---|---|---|
| Izquierda | **1 · Piezas** | Lo que quieres cortar. **Añadir** (el botón azul) trae piezas de todas las formas: archivos, biblioteca, dibujo, texto, imagen, lista de piezas. |
| Centro | Vista | Las chapas tal como quedan, en los dos modos. Debajo, las **cifras del trabajo**: piezas, chapas, densidad, tiempo de máquina, coste, entradas y a qué hora terminaría empezando ahora. |
| Derecha | **2 · Chapa** | Formato, medida, borde y separación; los botones de **almacén** y **comparar formatos** en su título. |
| | **3 · Colocación** | **Automática** o **Manual** (el interruptor está en su título), giros, tiempo de optimización y **Anidar**. |
| | **4 · Corte** | La **máquina** (un clic para ajustarla), el orden de corte y las opciones como fichas: ruta, línea de retal, números, plegado, línea común, esqueleto. **Simular** en su título. |
| | **Informe del resultado** | Un botón bajo el corte: despliega sobre la vista el resultado con palabras. |

**Informe del resultado** (el botón bajo Corte, F7, Ver › Informe del resultado, o un clic en cualquier cifra) despliega sobre la vista el resultado con palabras: retal, avisos, metros de corte, programas y el tiempo de máquina de cada chapa, con **Exportar** en su título. Cuando hay algo que mirar (piezas que no caben, solapes, un anidado desactualizado) el botón se pone naranja («Hay algo que mirar») y la cifra de piezas muestra «475 / 486». Los bloques de la derecha se pliegan con un clic en su nombre (se recuerda), para pantallas pequeñas (en una de 768 píxeles de alto, pliega uno). La marca está a la izquierda de la barra de menús y **Buscar una función** (Ctrl+K) a su derecha. Lo que ya está en el ribbon no se repite en los bloques: las exportaciones, los documentos, el G-code y el envío están en el ribbon (y en **Exportar** del informe).

**Ayuda.** **F1**, o el **?** a la derecha de las pestañas, abre el **manual de usuario** ([MANUAL.es.md](MANUAL.es.md)): primeros pasos, cada parte del trabajo y problemas frecuentes, con buscador. Las ventanas de la máquina, los postprocesadores, las tablas de corte y los modelos de IA tienen un botón **Ayuda** que abre su tema. Con el trabajo vacío, una tarjeta sobre la chapa muestra los **cuatro pasos** y abre un ejemplo ya preparado.

Entre los menús y la ventana hay una **barra de herramientas (ribbon)** con lo más usado, en **pestañas que siguen los pasos del trabajo**. Cada pestaña tiene pocos botones, así que todos se ven con su texto; se recuerda la última pestaña usada.

| Pestaña | Botones |
|---|---|
| Inicio | Abrir, Guardar, Exportar (SVG, DXF, G-code, presupuesto, hoja de taller, etiquetas, CSV o lista de piezas), Nuevo, Guardar como, **Datos del trabajo**; Deshacer, Rehacer; y todo el trabajo en una fila, **paso a paso**: Biblioteca, Dibujar, **Anidar**, Simular, **Postprocesadores**, Enviar |
| Piezas | Biblioteca, Dibujar, Texto, Imagen, Pieza plegada; Detalles, Revisar, Vaciar la lista |
| Colocación | **Anidar** (pasa a Detener mientras calcula), Automática / Manual, Llenar la chapa; Almacén, Comparar formatos, Zonas libres, Desanidar; Vista: Ajustar, Nombres, Ruta, Cotas, Mapa de calor, Medir |
| Corte | **Máquina**, **Tablas de corte**, **Postprocesadores**, Comparar máquinas; Simular, **Visor** de programas, G-code, **Enviar** (a la carpeta de la máquina), **Conectar** (en directo, GRBL); Línea de retal, Números, Línea común, Escudo |
| Documentos | Presupuesto, Lista de piezas (CSV), **Registro** de trabajos; Hoja de taller, Etiquetas, Planos, Hoja de plegado, Plegadora |

A la derecha de las pestañas, siempre a mano: buscar una función (Ctrl+K), atajos, **idioma** y tema claro / oscuro.

Los botones usan las mismas acciones que los menús, así que siempre coinciden: texto, atajo, si están activos y si están marcados. Al pasar el ratón se ve qué hace cada uno y su atajo. Solo en ventanas muy estrechas los botones pequeños se quedan con el icono; si aún no caben, también los grandes, en lugar de mostrar el texto cortado («Ex…ar»). No se ha quitado nada: todo sigue en los menús y en **Buscar una función**.

Los menús repiten esa misma estructura:

| Menú | Qué hay |
|---|---|
| **Archivo** | Nuevo, Abrir, Abrir reciente, **Abrir programa CNC**, Guardar, Guardar como, **Datos del trabajo**, **Exportar** (resultado en SVG o DXF, G-code, lista de piezas en SVG), **Documentos** (presupuesto, hoja de taller, etiquetas, CSV, **registro de trabajos**), Salir |
| **Editar** | Deshacer, Rehacer |
| **Piezas** | Dibujar, Biblioteca, Texto, Imagen, Editar, Quitar, Vaciar lista |
| **Colocación** | Anidar, Rellenar, modo automático o manual |
| **Ver** | Ajustar, Nombres, Cotas, Ruta de corte, Medir, tema claro u oscuro, **Idioma** |
| **Corte** | Simular, **Velocidad de la simulación**, Mapa de calor, **Enviar a la máquina**, Máquina, **Tablas de corte**, Comparar máquinas, **Orden de corte**, Línea de retal, Grabar números, Línea común, G-code, **Postprocesadores**, **Visor de programas CNC**, **Conectar con la máquina** |
| **Ayuda** | Buscar función, Atajos de teclado, Acerca de |

Antes, el menú Ver mezclaba la vista con todo lo del corte. Ahora lo del corte tiene su menú, y Archivo agrupa las exportaciones y los documentos en dos submenús. Son las mismas acciones, con los mismos atajos: no se ha quitado ninguna. El G-code está en Archivo › Exportar y en Corte.

**Atajos de teclado** (Ctrl+/, o Ayuda › Atajos de teclado). Muestra todos los atajos agrupados por menú, más las teclas de la vista (rueda, girar, quitar…) y las de la simulación.

**Buscar función** (Ctrl+K o Ctrl+Mayús+P). Es una paleta de comandos, como en los editores de código: escribes unas letras de lo que quieres hacer («retal», «guardar», «medir») y pulsas Intro. Están todas las funciones de los menús, con su menú y su atajo. No distingue mayúsculas ni acentos, y acepta las letras en orden con huecos: «gpr» encuentra *Guardar proyecto*. Lo que no se puede usar en ese momento sale en gris y al final. Sin escribir nada, lo último que usaste sale primero.

### Proyectos

**Guardar proyecto** (Ctrl+S) guarda el trabajo entero en un archivo `.nestalis`:
- la lista de piezas con sus cantidades;
- la chapa, el margen y la separación;
- los giros y el tiempo de optimización;
- la colocación exacta (del anidado o hecha a mano) y el modo;
- la máquina con todos sus ajustes;
- si la línea de retal está activa.

Al abrirlo (**Abrir**, Ctrl+O, o arrastrándolo a la ventana) todo queda como estaba, sin volver a anidar. Las coordenadas se guardan en las unidades internas, así que no se redondea nada. El archivo es JSON legible. Entre los ejemplos (ver abajo) hay uno ya anidado: *02 Complete nested job.nestalis*.
- **Guardar proyecto como…** (Ctrl+Mayús+S) lo guarda con otro nombre.
- **Autoguardado.** Cada minuto, si hay cambios sin guardar, se guarda una copia en la carpeta de datos del programa. Al cerrar bien, al guardar o al empezar un proyecto nuevo, la copia se borra. Si al arrancar sigue ahí (el programa o el ordenador se cerraron de golpe), Nestalis lo dice y ofrece **Recuperar**: el trabajo vuelve con su nombre y con los cambios marcados como pendientes de guardar.
- **Nuevo proyecto** (Ctrl+N) empieza con la lista y la chapa vacías.
- **Abrir reciente** recuerda los últimos diez proyectos y dibujos abiertos.
- El título de la ventana muestra el nombre del proyecto, con un punto (•) si hay cambios sin guardar. Al cerrar, al abrir otro proyecto o al empezar uno nuevo, se pregunta antes de perderlos.

### 1 · Piezas

- **Abrir…** importa las piezas de archivos **SVG o DXF**. También se pueden arrastrar los archivos a la ventana.
  - **SVG:** cada contorno cerrado es una pieza y los contornos interiores son agujeros. Si el archivo trae cantidades (`data-cantidad`), se respetan.
  - **DXF** (lo que sale de cualquier CAD): se leen líneas, arcos, círculos, polilíneas (con arcos de bulge), elipses y splines. Las piezas sueltas se encadenan en contornos cerrados. Un contorno dentro de otro es un agujero, y uno dentro de un agujero es otra pieza. Un texto dentro de una pieza le da nombre, y «soporte x4», «4x soporte» o «soporte 4 uds» piden 4 unidades. Las piezas idénticas dibujadas varias veces se juntan en una con su cantidad. Las unidades salen de la cabecera (`$INSUNITS`: pulgadas, cm, m…). También se lee la tercera coordenada: los arcos, círculos y polilíneas que un CAD 3D escribe vistos desde abajo (extrusión 0, 0, −1) se ponen del derecho en lugar de salir reflejados, y una pieza dibujada en otro plano (XZ, YZ o inclinado, como suelen salir los desarrollos de un modelo 3D) se pone en plano; el aviso al abrir lo dice. Las líneas en una capa de plegado o de marcado (un nombre con BEND, FOLD, PLEG, DOBL, BIEG, KANT, PLIAGE, MARK, GRAB, ENGRAV…: «PLEGADO», «Doblez», «BEND_UP») no son contornos: se quedan en su pieza como **líneas de plegado**, para grabarlas (ver 4 · Corte). Se avisa de los contornos abiertos y de los bloques sin descomponer, que se ignoran.
- **Biblioteca de piezas…** (Ctrl+B, o el botón Biblioteca). Piezas típicas de calderería a medida: eliges la forma, escribes las medidas, ves la pieza y la añades a la lista con su nombre y cantidad.
  - Hay **40 formas**, en grupos y con buscador (escribe «brida», «agujeros», «rueda»…; no importan los acentos ni las mayúsculas, y con varias palabras busca las que tengan todas):

    | Grupo | Formas |
    |---|---|
    | Placas | rectángulo (con radio en las esquinas), placa con agujeros en rejilla (filas × columnas), placa con cuatro colisas de ajuste, placa achaflanada, placa base, marco (con radios dentro y fuera), chapa perforada al tresbolillo, trapecio, triángulo |
    | Redondas | arandela, arandela abierta (en C), elipse, semicírculo, excéntrica, rueda aligerada (llanta, cubo y radios), sector de corona, polígono regular |
    | Bridas y uniones | brida (tornillos en círculo; con Ø central 0, ciega), brida cuadrada, brida ovalada de dos tornillos, orejeta de izado, esquinera con tres agujeros |
    | Perfiles y refuerzos | escuadra en L, pletina con colisa, cartela, placa en T, pieza en U, pieza en Z, cruz |
    | Mecánica | engranaje, piñón de cadena (ISO 606: paso y Ø del rodillo), rueda con chavetero (DIN 6885), cremallera (20°, del mismo módulo que el engranaje), biela, palanca |
    | Decoración y rótulos | estrella, flecha, corazón, luna, gota |
  - **Mis piezas:** clic derecho en una pieza de la lista › **Guardar en mi biblioteca**, y queda en el grupo «Mis piezas» de la biblioteca para cualquier otro trabajo (dibujada, importada de un DXF, hecha con texto o con una imagen…). Se añade con su nombre y la cantidad que quieras; **Quitar de mi biblioteca** la borra. Se guardan en `mis_piezas.svg`, en la carpeta de datos de Nestalis.
  - **Añadir y seguir** añade la pieza a la lista y deja la biblioteca abierta, para meter varias seguidas (una brida, sus juntas, la placa base…).
  - Si unas medidas no pueden ser (un agujero mayor que la pieza, tornillos que se tocan, un radio que no cabe), lo dice y no deja añadirla.
  - El nombre se pone solo a partir de las medidas (`brida_160_6t`, `engranaje_z24_m4`…), y se puede cambiar.
  - La última forma y sus medidas se recuerdan.
- **Texto a piezas…** (Ctrl+Mayús+T, o el botón Texto). Escribes un texto, eliges la fuente (negrita o no), la altura de las mayúsculas en mm y cuántos juegos quieres.
  - **Letras sueltas:** cada letra sale como una pieza para cortar, con sus huecos (la A, la O, el 8). La vista previa muestra el resultado. Las letras repetidas se juntan en una pieza con más unidades, y las piezas sueltas de una letra (el punto de la i) son piezas aparte.
  - **Placa con el texto calado:** sale una placa con un borde a elegir y las letras como agujeros, para rótulos y plantillas. Los interiores de letras como la O se caen al cortar, así que no se cuentan como piezas.
- **Plegadora…** (menú Corte, o el grupo *Documentos* de la cinta). La plegadora a la que van las piezas plegadas: la **abertura de la V** (Auto: 6 t hasta 3 mm, 8 t hasta 10 mm, 10 t por encima), el **pliegue más largo** que admite, su **fuerza** en toneladas, el **material** (S235, S355, galvanizado, inoxidable 304, aluminio, o cualquier resistencia a tracción), el **radio interior** (o *Según la V*: V / 6) y el **factor K**; **Medir…** lo calcula con una probeta: se teclea el largo de la tira antes de plegarla, el ángulo y las dos alas medidas después (por fuera o por dentro), y da el factor K de tus herramientas y tu material con su tolerancia y su deducción de plegado (`kFactorFromTest`). El **tiempo** de plegadora (una preparación por tipo de pieza y unos segundos por pliegue) y su **coste por hora** entran en el presupuesto (una línea con los minutos y el coste, repartida entre las piezas), en los detalles de la pieza y en cada página de la hoja de plegado («unos 25 min en la plegadora»). Muestra lo que dan para el espesor del trabajo: V, radio, ala mínima (0,7 · V), toneladas por metro y el pliegue más largo que puede hacer. Con *Comprobar con ella el largo y la fuerza de cada pliegue*, la revisión F8 marca los pliegues más largos que la plegadora o que piden más fuerza de la que tiene; los detalles de la pieza dan la fuerza del pliegue más pesado, y el asistente de pieza plegada, la fuerza por pliegue.
- **Exportar desarrollos (DXF)…** (Archivo › Exportar). Las piezas de la lista, planas y en fila, para cualquier CAD u otro taller: contornos en CUT, agujeros en HOLES, cada línea de plegado en la capa de su sentido y ángulo (**BEND_UP_90**, **BEND_DOWN_45**, BEND_UP_22.5), líneas de marcado en MARK, «UP 90°» junto a cada pliegue y el nombre de cada pieza con sus copias («soporte x4») dentro de ella. Nestalis lo vuelve a abrir con las mismas piezas, copias, líneas y ángulos. *Exportar resultado (DXF)* pone las líneas de plegado de las chapas en esas mismas capas. Motor: `flatPatternsDxf`, `bendLayerName`, `layerBendAngle`.
- **Hoja de plegado (PDF)…** (Archivo, Documentos). Una página por cada pieza que se pliega, para el operario de la plegadora: el **desarrollo** con las líneas de plegado numeradas en el **orden sugerido** (primero las alas más cortas, de los bordes hacia dentro; azul hacia arriba, naranja hacia abajo), la pieza **plegada en 3D** y una tabla con el **ángulo**, el **sentido**, el **ala al tope** y la otra, el **tope** sobre la pieza plana, el **largo**, la **fuerza** y una casilla para marcar de cada pliegue; al pie, los agujeros cerca de un pliegue y similares. Motor: `bendSteps`, `bendForce`, `PressBrake`.
- **Pieza plegada…** (Ctrl+Mayús+B, *Pieza plegada* en la cinta, o **Añadir**). Un perfil plegado o una bandeja a partir de las cotas del plano, y Nestalis calcula el **desarrollo exacto** que hay que cortar.
  - Se elige un **angular (L)**, una **U**, una **Z**, un **omega**, una **bandeja** (caja sin tapa, con las esquinas recortadas y un alivio para que los pliegues no se rasguen) o un **perfil a medida** (hasta 12 alas, cada una con el pliegue que la sigue: + hacia arriba, − hacia abajo).
  - Se teclean las cotas (A, B, C sobre un croquis del perfil), el ángulo de plegado y el largo; una fila de **agujeros** en cualquier ala (diámetro, cuántos, distancia a los extremos, centrados en la parte plana del ala; revisados frente a los pliegues); y si el plano las mide al **exterior** o al **interior** de los pliegues; el **espesor** (el del material del presupuesto), el **radio interior** y el **factor K** (los mismos que la vista 3D del editor).
  - El desarrollo es la suma de los tramos rectos de las alas más la tolerancia de cada pliegue, θ · (r + K · t); cada cota exterior llega al vértice virtual exterior, (r + t) · tan (θ / 2) más allá del pliegue.
  - Muestra la pieza **plegada en 3D** (se gira y se acerca) y el desarrollo con las líneas de plegado a trazos y sus ángulos, su medida, su peso y su medida plegada. Avisa de un ala demasiado corta para la matriz y rechaza, con el motivo, las cotas que no se pueden plegar.
  - **Añadir a las piezas** la lleva a la lista con sus líneas y ángulos de plegado (para grabarlas, verla en 3D, revisarla y presupuestarla), con un nombre según sus cotas («Perfil U 30×60×30 L200 e2»). Motor: `developProfile`, `developTray`, `bendAllowance`, `bendSetback`, `bendDeduction` (`nestalis/SheetMetal.hpp`).
- **Imagen a pieza…** (Ctrl+Mayús+I, o el botón Imagen). Calca la silueta de una imagen PNG, JPG, BMP, GIF o WebP: un logo, un dibujo o una foto con fondo liso.
  - Lo oscuro es material; con **Invertir**, lo claro. Si la imagen tiene transparencia, lo transparente es fondo.
  - El **umbral** decide qué cuenta como oscuro. El **suavizado** quita los escalones de los píxeles: redondea las curvas pero deja las esquinas vivas. El **ancho** en mm fija el tamaño real.
  - Cada mancha separada es una pieza, los huecos quedan como agujeros y las motas sueltas se ignoran. La vista previa pinta los contornos sobre la imagen.
- **Dibujar…** abre el editor de piezas (más abajo). **Editar** (o doble clic) abre en el editor la pieza seleccionada; **Quitar** la elimina.
- El menú **⋯** del bloque tiene *Guardar lista…* (la lista sola, como SVG), *Importar lista de piezas (CSV)…*, *Multiplicar las cantidades…* y *Vaciar lista*.
- **Importar lista de piezas (CSV).** La lista de materiales que saca el ERP o el CAD: una línea por pieza con el archivo (DXF o SVG), la cantidad y, si se quiere, el nombre. Se abre también con Abrir o arrastrándola a la ventana.
  - Vale con `;` (Excel en español), coma o tabulador, con o sin cabecera. La cabecera puede estar en cualquiera de los idiomas del programa (`Archivo;Cantidad;Nombre`, `File,Qty,Name`, `Datei;Menge;Bezeichnung`…), en cualquier orden. Una columna `Relleno` (`Filler`, `Füllteil`, `Remplissage`…) marca las piezas de relleno, y una columna `Urgente` (`Urgent`, `Dringend`…) las urgentes: todo lo que no sea vacío, `0` o `no`.
  - Los archivos se buscan junto a la lista; si falta la extensión, prueba `.dxf` y `.svg`. La cantidad admite «3», «3 uds», «3 pcs». Las líneas que empiezan por `#` son notas.
  - Si el archivo tiene una sola pieza, la cantidad de la lista es la suya; si tiene varias (un conjunto), cada una se multiplica por esa cantidad.
  - Lo que no se puede cargar (un archivo que no está, una cantidad que no es un número) se dice al final, con el número de línea del fichero; el resto se carga igual.
- **Buscar en la lista.** Con diez tipos de pieza o más aparece un buscador encima de la lista: muestra solo las piezas cuyo nombre lleva lo escrito (sin importar acentos ni mayúsculas; con varias palabras, las que tienen todas).
- **Multiplicar las cantidades…** Para hacer varios conjuntos iguales: todas las cantidades de la lista por un mismo número.
- **Añadir la simétrica (espejo)** (Ctrl+M, en el menú Piezas o con el botón derecho en la pieza). Añade a la lista la pieza vista en un espejo, con el nombre «soporte (espejo)»: la pieza de la izquierda y la de la derecha de un mismo conjunto. Mismo tamaño y área; los agujeros van con ella.
- **Revisar las piezas** (Piezas › *Revisar las piezas…*, F8, el botón *Revisar* de la cinta): busca en cada pieza lo que puede no cortarse bien, para el espesor del material y el ancho de corte de la máquina: zonas más finas que el haz (se queman), agujeros más pequeños que el espesor (salen cónicos o no salen), ranuras y entallas más estrechas que el espesor, almas finas entre agujeros o junto al borde y puntas agudas, piezas más grandes que la chapa en todos sus giros posibles y piezas tan pequeñas que pueden caer entre las lamas. En las piezas con **líneas de plegado** (las que tienen ángulo), lo que le costará a la plegadora: **agujeros demasiado cerca de un pliegue** (a menos de dos espesores más el radio interior: el pliegue los deforma), **alas demasiado cortas para la matriz** (menos de cuatro espesores, medidas al exterior), **líneas de plegado que atraviesan un agujero** y líneas que **se cruzan** en la pieza (un error). Cada pieza se dibuja con sus líneas de plegado a trazos y las zonas rodeadas (rojo: error, ámbar: aviso); **Marcar para taladrar los agujeros de menos de N mm** ajusta la máquina para que grabe una cruz en vez de cortarlos, y **Editar la pieza…** la abre en el editor. En la lista, las piezas con algo que revisar llevan ⚠ (✖ si es un error) y la línea de debajo dice cuántas son.
- **Detalles de la pieza** (Piezas › *Detalles de la pieza…*, Alt+Intro, el botón *Detalles* de la cinta, o clic derecho › *Detalles y cuántas caben…*): la pieza dibujada con sus cotas y líneas de plegado, su medida, superficie neta, longitud de corte, entradas, peso, coste de material y tiempo y coste de corte en la máquina actual. Si la pieza se pliega, también sus **pliegues** con sus ángulos, su **medida plegada** y el **coste de plegado** (el precio por pliegue del presupuesto), y la pieza **plegada en 3D** junto al dibujo plano (*Plana* / *Plegada (3D)*). **¿Cuántas caben?** llena una chapa vacía del trabajo con copias suyas (misma separación, borde y giros) y dice cuántas caben, cuánto de la chapa ocupan y lo que cuesta cada una si se cobra la chapa entera; **Poner la cantidad a N** (para una o varias chapas llenas) lleva ese número a la lista.
- **Pieza de relleno** (clic derecho › *Pieza de relleno (solo en el hueco libre)*). Piezas de stock, arandelas de repuesto, escuadras para la estantería: sus copias solo van al hueco que dejan las demás piezas en las chapas que usan, tantas como quepan y hasta su cantidad; nunca se abre una chapa para ellas. En la lista sale «relleno ·» debajo del nombre, y en el informe «Piezas de relleno: 38 de 300 caben en el hueco libre»; las que no caben no son un aviso. Va en el proyecto, en la lista de piezas SVG (`data-relleno="1"`) y en la línea de órdenes (`fillersLeft` en el resumen).
- **Pieza urgente** (clic derecho › *Urgente (en las primeras chapas)*). Una pieza que se necesita antes (un pedido urgente, las piezas que espera el soldador): sus copias se anidan antes que las demás, así que van en las primeras chapas, las que se cortan primero, y las otras piezas rellenan el hueco que dejan. En la lista sale «urgente ·» debajo del nombre, en el informe «Piezas urgentes: todas en las chapas 1–2: córtalas primero», y la hoja de taller se lo dice al operario. Una pieza es urgente o de relleno, no las dos cosas. Va en el proyecto, en la lista de piezas SVG (`data-urgente="1"`), en una columna `Urgente` de la lista CSV (`Urgent`, `Dringend`…) y en la línea de órdenes (`urgentSheets` en el resumen). Motor: `Part::urgent`.
- **Giros de esta pieza** (clic derecho en la pieza). Además de los «Giros permitidos» del trabajo, cada pieza puede tener su regla:
  - **Los del trabajo** (lo normal).
  - **Solo 0° y 180° (sentido del laminado):** para chapa cepillada, pulida, con grano o madera con veta, donde la pieza tiene que ir a lo largo y no puede cruzarse.
  - **Sin girar (como está dibujada):** siempre en la posición del dibujo.

  En la lista se ve debajo del nombre («↔ laminado · 380 × 240 mm», «sin girar · …»). El anidado solo prueba los giros que la pieza permite (si ninguno de los del trabajo vale, la deja a 0°), y a mano la tecla R se los salta: una pieza con laminado gira de media vuelta en media vuelta, y una sin girar no gira. La regla va en el proyecto y en la lista de piezas SVG (`data-giros="0,180"`).
- **Ejemplos.** Ya no hay botones de ejemplo: los ejemplos son ficheros, y se abren como cualquier otro (Abrir, Ctrl+O, o arrastrándolos). Vienen dentro del programa y, al arrancar, se copian a **Documentos › Nestalis › Ejemplos**; la primera vez, Abrir empieza en esa carpeta, y con la lista vacía hay un enlace a ella. Si se borra o se estropea uno, vuelve a aparecer la próxima vez.

  | Fichero | Qué es |
  |---|---|
  | `01 Assorted parts.svg` | Una lista de piezas: 42 distintas, de 20 a 380 mm, 486 unidades. Se añaden a la lista, como antes el botón de ejemplo. |
  | `02 Complete nested job.nestalis` | Un proyecto con esas piezas ya anidadas en cinco chapas, con orden de trabajo, cliente y notas: para simular, ver la hoja de taller o enviarlo a una carpeta. |
  | `03 Parts from a CAD drawing.dxf` | Piezas dibujadas en CAD, con su nombre y cantidad en un texto. |
  | `04 CNC program for the viewer.nc` | El programa de corte del trabajo 02: se abre en el visor de programas. |
  | `05 Bent parts (flat patterns).dxf` | Ocho desarrollos de chapa de 2 mm con sus líneas y ángulos de plegado: un angular, una U con agujeros, una Z, un omega, un vierteaguas plegado a 135°, una bandeja, una placa con un agujero demasiado cerca del pliegue (para que lo encuentre F8) y una cartela plegada a 45° con una línea solo de marcado. |
  | `06 Bent parts nested job.nestalis` | Esas 28 piezas ya anidadas: para probar los detalles de la pieza en 3D, la revisión F8, la hoja de plegado y el presupuesto con precio por pliegue. |

  En el código fuente están en `apps/gui/examples/`.
- Cada fila muestra la pieza, su nombre, su tamaño y la cantidad. El botón derecho sobre una fila abre las mismas acciones.

### 2 · Chapa

**Material** y **espesor** de la chapa (bajo el tamaño): el presupuesto, los documentos, los nombres de los programas y la **tabla de corte** de la máquina los siguen. Debajo, la tarjeta dice qué da la tabla para ese material y espesor, o propone elegir una.

**Formato** elige un tamaño comercial: chapas de 2000 × 1000, 2500 × 1250, 3000 × 1500, 4000 × 2000 y 6000 × 2000 mm, tableros de 2440 × 1220 (8 × 4 pies) y 2500 × 1250, y planchas de 1000 × 600 y 600 × 400 para láseres de mesa. Al escribir el ancho y el alto a mano, el selector muestra el formato que coincide o «Personalizado».

Se puede cambiar en cualquier momento y en los dos modos. En modo manual las piezas se quedan donde están, y las que ya no caben se marcan en rojo.

**Almacén de chapas y retales** (botón **Almacén…** junto al formato, o Colocación › Almacén…, Ctrl+Mayús+A). Lo que hay en el taller: chapas enteras y retales guardados de otros trabajos, con material, espesor, medida, cantidad, ubicación («Estantería 2») y una nota. Es común a todos los proyectos del ordenador (`almacen.json`).

**Comparar formatos de chapa…** (menú Colocación, o *Formatos* en el ribbon). ¿Qué chapa le va a este trabajo? Se anida en cada formato comercial y en lo que tiene el almacén de su material y espesor (primero los retales), uno detrás de otro y sin parar la ventana, y se compara: chapas que hacen falta, piezas que no caben, aprovechamiento, kilos y coste del material (el material del presupuesto) y el retal que queda. Salen marcadas la chapa más barata en la que cabe todo y la que menos desperdicia; si del almacén hacen falta más chapas de las que hay, lo dice. **Usar esta chapa** toma su medida (y, si es del almacén, su material) y vuelve a anidar.

**Zonas libres** (Colocación › *Zonas libres en la chapa…*, *Zonas* en el ribbon, o el tercer botón del título del bloque). Donde no puede ir ninguna pieza, en todas las chapas del trabajo: las garras que sujetan la chapa, una zona dañada o marcada, una esquina ya usada. Se dibujan arrastrando sobre la chapa, se mueven arrastrándolas y Supr quita la seleccionada; o se escriben en la tabla (mm desde la esquina superior izquierda). **Añadir una franja en un borde** pone una franja de 50 mm a lo largo del borde izquierdo, derecho, superior o inferior, donde van las garras. Las piezas guardan el margen con las zonas como con el borde: en el anidado automático, en el modo manual (una pieza que se suelta encima se desliza fuera; una que se mueve encima se pone en rojo), en *Rellenar*, *¿Cuántas caben?* y *Comparar formatos de chapa* (recortadas a cada formato). El corte del esqueleto las rodea. Salen rayadas en la vista y en la hoja de taller; el informe dice cuántas hay y cuánta chapa ocupan; el aprovechamiento sigue contando la chapa entera, que se paga entera. Van en el proyecto. Motor: las zonas son agujeros de la chapa (`Bin::boundary.holes`).

- **Usar en este trabajo** (o doble clic): su medida pasa a ser la chapa del trabajo, y su material y espesor los del presupuesto, la hoja de taller y los nombres de los programas. Después se vuelve a anidar.
- **Guardar el retal de este trabajo:** apunta el retal aprovechable que deja la última chapa (el mismo que dice el informe), con su medida y una nota («Retal de la OT 2024-118, chapa 5»).
- **Descontar las chapas del trabajo:** quita de la entrada elegida las chapas que usa el trabajo, y avisa si no había bastantes.
- Los retales salen antes que las chapas enteras de su material (mejor gastar primero lo que sobra). Los que son más pequeños que la pieza más grande del trabajo salen en gris. Abajo, cuántas chapas y retales hay y cuántos m².
- Se puede filtrar por texto o ver solo el material del trabajo; añadir, editar y quitar entradas.

### 3 · Colocación

**Automática.** Eliges los giros permitidos (ninguno, 0° y 180°, cada 90°, cada 45° o **cada 15°** para piezas irregulares: más apretado y más lento) y el tiempo de optimización y pulsas **Anidar** (F5). El primer anidado (también con «Sin optimizar») prueba tres maneras a la vez: cada pieza girada como mejor encaja en ese momento, todas como están dibujadas y todas giradas 90°, y se queda con la mejor. Así, ocho placas de 400 × 250 en chapa de 1000 × 600 salen en dos chapas de cuatro, y no en tres de tres puestas de pie. El primer anidado aparece enseguida y se va sustituyendo por otros mejores; **Detener** se queda con el mejor hasta ese momento. Con «cada 45°» o «cada 15°» van primero los ángulos rectos: una pieza se inclina donde no cabe de otra manera o donde la búsqueda ve que compensa, así que las chapas nunca salen más vacías que con «cada 90°». Si después cambias la lista o la chapa, el informe avisa de que el anidado ya no corresponde. Si habías retocado la colocación a mano, se pide confirmación antes de sustituirla.

**Manual (mecanizado).** Parte de lo que haya en pantalla: el último anidado o una chapa vacía. Ctrl+1 y Ctrl+2 cambian de modo, y el cambio no borra nada.

- **Arrastra** una pieza de la lista a la chapa para colocarla, o selecciónala y pulsa **Colocar** para ponerla en el primer hueco libre (si hace falta, se abre otra chapa).
- **Arrastra** una pieza colocada para moverla, también a otra chapa. **R** la gira 90° (Mayús+R en sentido contrario), **Supr** la quita y **Esc** deselecciona. Las **flechas** la mueven 1 mm (con Mayús 10 mm, con Ctrl 0,1 mm), para ajustarla al milímetro; con la colisión activada solo se mueve si cabe ahí. Con **Ctrl+Mayús+flecha** se empuja en esa dirección hasta que toca otra pieza o el margen (a una décima de mm), para apretar las piezas a mano. Al seleccionar una pieza, la barra de la vista muestra su nombre y los botones de girar y quitar.
- **Colisión activada**: una pieza nunca se solapa con otra. Si la sueltas encima de algo, se desliza al sitio libre más cercano, que puede estar **dentro del hueco** o de la concavidad de otra pieza. Respeta la separación y el margen igual que el anidado automático, porque usa los mismos NFP.
- **Colisión desactivada**: la pieza se queda donde la sueltas, aunque pise otra o se salga de la chapa. Esas piezas se marcan con borde y rayado rojos, y el informe dice cuántas hay.
- **Chapas** (− / +) quita o añade chapas.
- **Rellenar** (Ctrl+Mayús+F, o en el menú del botón derecho de la lista). Llena el hueco libre de una chapa con copias de la pieza seleccionada en la lista, tantas como quepan. Respeta la separación, el margen y los giros permitidos, y las piezas pueden entrar en los huecos de otras. La chapa es la de la pieza seleccionada en la vista o, si no hay ninguna, la última, que es donde suele quedar el retal. Sirve para aprovechar la chapa con piezas de stock. Las copias que pasan de la lista se cuentan aparte en el informe, y todo el relleno se deshace de una vez con Ctrl+Z.

**Vaciar las chapas (desanidar)** (menú Colocación, el botón encima de la vista o Ctrl+Mayús+Supr). Quita de golpe todas las piezas de las chapas y deja una chapa vacía del mismo tamaño, en los dos modos. La lista de piezas no se toca. Es un solo paso de deshacer: Ctrl+Z lo vuelve a poner todo donde estaba.

### Vista

**Deshacer y rehacer** (Ctrl+Z, Ctrl+Y, también en la barra de la vista). Deshacen los cambios en la chapa: mover, girar, colocar o quitar piezas, cambiar la chapa o el margen, añadir o quitar chapas, e incluso un anidado completo, que cuenta como un solo paso. También los de la lista de piezas: quitar una pieza o vaciar la lista, cambiar cantidades, multiplicarlas, añadir la simétrica o importar una lista. Así se puede volver a la colocación hecha a mano si se pulsa Anidar por error.

Encima de cada chapa va «Chapa 3 · 77 % · 49 pzs»; si la chapa sale estrecha en pantalla (un retal, o mucho alejamiento), la etiqueta se acorta («Chapa 3 · 77 %», «Chapa 3») para no pisar la de al lado, y se vuelve a ajustar al acercar o alejar.

**Nombres de las piezas** (Ctrl+L, o el botón de la etiqueta). Escribe el nombre de cada pieza en el punto más alejado de sus bordes y agujeros, al tamaño que cabe. Si el nombre no cabe, pone su número en la lista.

**Cotas** (Ctrl+Mayús+D, o el botón Cotas; activadas de entrada). Al seleccionar una pieza en modo manual se acota sola, y las cotas la siguen mientras se arrastra:
- su ancho y su alto, con líneas de cota y flechas;
- dónde está: X desde el borde izquierdo de la chapa e Y desde el borde de abajo, que son las coordenadas de la máquina;
- el Ø de sus agujeros redondos, una vez por cada tamaño. Los agujeros que no son redondos, aunque tengan las esquinas redondeadas, no se acotan.

**Medir** (M, o el botón de la regla). Dos clics miden la distancia entre dos puntos, con Δx, Δy y el ángulo, sobre la vista y en la barra de estado. Los puntos se ajustan a las esquinas de piezas y chapas (cuadrado) o a sus bordes (triángulo); lejos de ellos se mide en el punto exacto (cruz). Un tercer clic empieza otra medida, Esc la borra y un segundo Esc sale de la herramienta. Mientras se mide, los clics no mueven piezas.

Rueda para el zoom, arrastrar el fondo para mover la vista, y doble clic (o F) para ajustarla a la ventana. Las chapas se colocan en una cuadrícula que aprovecha el tamaño de la ventana. Cada una lleva su número, su ocupación y cuántas piezas tiene. Al pasar el ratón por una pieza se ven su giro y su posición.

### 4 · Corte

Con piezas en la chapa (del anidado o colocadas a mano), el programa calcula cómo las cortaría la máquina y lo mantiene al día con cada cambio:

- **Tiempo, coste y entradas.** Tiempo de máquina (corte, desplazamientos en vacío y perforaciones), coste según el precio por hora, y número de perforaciones (una por contorno). Debajo, los metros de corte y en vacío. El tiempo de cada chapa está en el gráfico de tiempos.
- **Cambio de chapa.** En el diálogo de la máquina se puede poner lo que se tarda entre chapa y chapa: sacar la cortada, cargar la siguiente y escuadrarla. Se suma una vez por cada chapa con piezas al tiempo, al coste, al presupuesto (repartido entre las piezas como el corte), a la comparativa de máquinas y a la hoja de taller. El bloque Corte dice cuánto suma. Por defecto vale «No contar».
- **Agujeros para taladrar.** En el diálogo de la máquina, «Agujeros para taladrar»: los agujeros más pequeños que esa medida (lado mayor) no se cortan, sino que se marca una cruz en su centro, con la potencia y la velocidad de grabado, antes de cortar. Es lo que se hace con plasma y oxicorte, que no sacan bien agujeros menores que el espesor: luego se taladran. Ahorra perforaciones y tiempo; el bloque Corte dice cuántos hay, la hoja de taller lo apunta y el G-code los lleva en el bloque de grabado. Se guarda con la máquina y en el proyecto.
- **Escudo del cabezal** (Corte › *Escudo del cabezal*, Ctrl+Mayús+U, el chip *Escudo*; clic derecho o *Ajustes del escudo del cabezal…* para sus ajustes): aparta el cabezal de las piezas que pueden volcar una vez cortadas. Una pieza o la pepita de un agujero que no se apoya bien en las lamas vuelca: un extremo cae entre ellas y el otro se levanta, justo por donde puede pasar después el cabezal; es la causa habitual de los choques del cabezal en los láseres de fibra. El escudo:
  1. **predice qué piezas vuelcan**: las lamas son filos a una distancia fija, a lo alto o a lo ancho de la chapa; como no se sabe dónde apoya la chapa sobre ellas, prueba 16 posiciones. En cada una la pieza toca las lamas donde cruzan su material (los agujeros cuentan) y se apoya si toca dos lamas o más con su centro de masas dentro del polígono de los apoyos; si no toca ninguna, cae. Una pieza que vuelca en al menos la parte de las posiciones marcada como riesgo (30 % por defecto) y no es diminuta es un riesgo;
  2. **corta antes las vecinas**: los contornos a menos de cierta distancia de una pieza con riesgo se cortan antes de liberarla, para no tener que cortar nada a su lado después (salvo que no quede otra);
  3. **sujeta las piezas que volcarían** con microuniones (una por defecto, en el lado opuesto a la entrada), solo esas y solo si se pide; las pepitas nunca se sujetan;
  4. **lleva cada desplazamiento rodeando las piezas que pueden estar levantadas**: cada una se envuelve en un polígono convexo de 16 lados más la holgura del cabezal, y el desplazamiento que lo cruzaría va por el camino más corto alrededor (A* sobre un grafo de visibilidad de sus esquinas, luego estirado). Junto a la pieza que acaba de cortar, el cabezal se aparta de la pieza misma; donde las holguras de piezas muy juntas cierran todos los huecos, pasa entre ellas. Los desvíos van al programa como desplazamientos rápidos (todos los postprocesadores), al tiempo y a la simulación; las piezas se ven, punteadas en ámbar, con la ruta de corte; el informe dice cuántas piezas pueden volcar, cuántas se sujetaron, se cortaron después o se rodearon (y el recorrido extra); la hoja de taller avisa al operario.
  Los ajustes muestran, mientras se cambian, cuántos tipos de pieza y pepitas de agujero del trabajo pueden volcar, y la pieza con más riesgo sobre las lamas.
- **Entrada en arco.** En el diálogo de la máquina: la entrada es un cuarto de círculo (radio: la longitud de entrada) que llega al contorno tangente a él, para que el inicio no deje marca; donde no cabe (una esquina interior cerrada, un agujero pequeño) es recta.
- **Salida (lead-out).** En el diálogo de la máquina: al cerrar el contorno el haz sigue esa distancia hacia el retal antes de apagarse, en arco si la entrada es en arco y recta si no; ninguna donde no hay sitio.
- **Entrar por los lados, nunca por una esquina.** En el diálogo de la máquina: cada contorno se perfora y se entra por el centro de uno de sus lados rectos (de al menos 5 mm, o el doble de la entrada), con la entrada perpendicular, para que las esquinas salgan vivas, sin quemadura ni pico. Los contornos redondos se entran como siempre, por el punto más cercano al cabezal. La longitud de corte es la misma. La hoja de taller lo apunta.
- **Bucles en esquinas vivas.** En el diálogo de la máquina: el tamaño del bucle y el ángulo por debajo del cual una esquina es viva (95° de serie, así que cuentan las esquinas en escuadra). En chapa gruesa el cabezal frena y gira en cada esquina, y el calor la quema y la redondea. Con bucles, el corte sigue recto más allá de cada esquina viva de la pieza, da la vuelta en el retal y vuelve a entrar en la esquina ya en la dirección del lado siguiente: el cabezal nunca se para ni gira sobre la pieza y la esquina sale viva. El bucle va por los lados compensados, así que la pieza conserva su medida; las esquinas donde se acercaría a otro contorno (piezas muy juntas) se cortan como siempre. Los agujeros solo los llevan en sus puntas agudas, nunca en sus esquinas (para el material que rodea un agujero cuadrado son de 270°). Cuenta en el tiempo, la simulación y todos los programas; el informe y la hoja de taller los cuentan. Motor: `CutParams::cornerLoop`, `cornerLoopAngle`.
- **Sobrecorte.** En el diálogo de la máquina: al cerrar cada contorno, el corte sigue unos milímetros más allá del punto de entrada, para que la pieza quede suelta del todo y no deje pico (lo habitual con plasma y chapa gruesa). Nunca pasa de un cuarto del contorno. Cuenta en el tiempo, va en el programa y la hoja de taller lo apunta.
- **Hora estimada de fin.** «Empezando ahora, terminaría a las 21:24» (o «mañana a las…»), con los cambios de chapa incluidos. Se actualiza sola cada medio minuto.
- **Opciones de corte.** Debajo del orden de corte hay tres interruptores: línea de retal, grabar números y línea común. Son las mismas opciones del menú Corte y del ribbon, y siempre coinciden.
- **Corte en línea común** (Ctrl+Mayús+L, o el botón Línea común). Si dos piezas quedan separadas exactamente un ancho de corte, sus recorridos compensados coinciden en el borde que comparten. Con esta opción, ese borde se corta una sola vez: al pasar por la segunda pieza, el cabezal recorre el tramo ya cortado con el haz apagado y a velocidad de vacío.
  - Es lo habitual con piezas rectangulares en rejilla. En la prueba, con 104 rectángulos de 100 × 50 mm, el corte baja de 31,3 m a 17,2 m y el tiempo de 7 min 38 s a 4 min 51 s.
  - Al activarla, si la separación entre piezas no es igual al ancho de corte, ofrece ajustarla y volver a anidar.
  - El bloque Corte dice cuántos metros se cortan una sola vez, o avisa si no hay ningún borde compartido. En la ruta, los tramos comunes se ven como recorrido en vacío. En el G-code van con `M5 (linea comun)` y `G0`.
- **Comparar máquinas…** (Ctrl+Mayús+M, o el botón Comparar). Calcula este mismo trabajo (las mismas chapas, el mismo orden, las mismas microuniones y opciones) en cada máquina de la lista y en la que estás usando.
  - Muestra tiempo y coste con barras, la diferencia de tiempo frente a la máquina actual, los metros de corte y las perforaciones. La más rápida y la más barata salen marcadas.
  - **Usar esta máquina**, o un doble clic, cambia a la elegida.
  - Cada máquina lleva sus valores de ejemplo para su material: compara solo las que sirvan para el tuyo.
- **Orden de corte**, elegido debajo del gráfico (se recuerda y va en el proyecto). Los agujeros siempre van antes que el contorno que los rodea.
  - **Lo más corto:** la pieza más cercana después. Es el mínimo recorrido en vacío.
  - **Por columnas, de izquierda a derecha:** avanza por franjas, así lo cortado queda atrás y el retal se corta al final.
  - **Repartir el calor por la chapa:** cada contorno se corta a unos 150 mm, como mínimo, de los cuatro últimos, para que la chapa no se caliente en una zona y no se deforme. Los agujeros de una pieza y su contorno van seguidos. En el ejemplo grande hace unas dos veces más recorrido en vacío.
- **Gráfico de tiempos.** Una barra por chapa, todas a la misma escala, dividida en corte, perforación, grabado y vacío. Se ve de un vistazo qué chapa es la más larga y en qué se va el tiempo. Al pasar el ratón salen los minutos y porcentajes, y con un clic la vista se centra en esa chapa.
- **Máquina…** Tipo de máquina, velocidad de corte y en vacío, tiempo de perforación, longitud de la entrada, ancho de corte, microuniones, potencia y velocidad de grabado, y coste por hora. Hay trece máquinas típicas para empezar, de siete tipos: láser de fibra (acero de 1 y 2 mm, inoxidable y aluminio de 3 mm), láser CO₂ (contrachapado y metacrilato), plasma (acero de 6 y 12 mm), oxicorte (acero de 25 mm), chorro de agua (aluminio y vidrio), fresadora CNC (tablero de 18 mm) y cuchilla oscilante (cartón). Sus valores son orientativos. La elección se recuerda entre sesiones.
- **Tablas de corte…** (pestaña Corte o menú Corte): a qué velocidad, con qué tiempo de perforación, sangría, entrada, potencia y gas corta una máquina **cada material en cada espesor**, como las dan los fabricantes. Una máquina que sigue una tabla toma de ella sus ajustes cada vez que cambian el material o el espesor de la chapa: los de ese espesor, o calculados entre los dos más cercanos (la velocidad en escala logarítmica, lo demás en línea recta); más fina que la tabla, su fila más fina; más gruesa, nada (se usan los valores propios de la máquina y la tarjeta lo avisa en naranja). Vienen cinco tablas, cifras aproximadas para empezar: **láser de fibra 3 kW** (acero con N₂ u O₂, inoxidable, aluminio, latón), **láser CO₂ 100 W** (madera y metacrilato, con potencia), **plasma de aire 65 A** (los agujeros menores que el espesor se marcan para taladrar), **oxicorte** (de 6 a 100 mm) y **chorro de agua con abrasivo**. Duplica una y pon las cifras de tu máquina, o **importa un CSV** de una hoja de cálculo (punto y coma o comas, decimales con punto o coma, nombres de columna en cualquiera de los cinco idiomas); **expórtala** igual. En la ventana de la máquina, una máquina que sigue una tabla muestra sus valores y no se pueden escribir allí. La potencia va en la palabra S de los controles que la usan, y el gas y su presión en los comentarios del programa y en la hoja de taller.
  - **Máquinas del taller.** «Guardar en el taller…» guarda la máquina, con su nombre («Láser 1», «Plasma de la nave 2»), sus valores, su postprocesador y su carpeta. Salen las primeras de la lista, encima de las típicas, y también en Comparar máquinas. «Quitar del taller» la borra.
  - **Salida de programas.** La carpeta de la máquina, cómo se llaman sus programas y si se deja también la hoja de taller (ver «Enviar a la máquina»).
- **Ancho de corte (kerf).** El haz, la boquilla o la fresa se llevan material. El recorrido se desplaza medio ancho hacia el retal: hacia fuera en los contornos y hacia dentro en los agujeros. Así las piezas salen a su medida. El G-code ya va compensado y lo dice en la cabecera, así que no hay que usar G41/G42. Si el ancho es mayor que la separación entre piezas, el bloque Corte avisa.
- **Microuniones.** Pequeños tramos sin cortar que sujetan la pieza a la chapa, para que no se mueva ni caiga entre las lamas. Se elige cuántas por pieza, su ancho y a partir de qué tamaño se ponen. Van repartidas por el contorno exterior, lejos de la entrada, y nunca en los agujeros. En la ruta se ven como cuadraditos verdes. En el G-code, la máquina apaga (M5) y vuelve a encender (M3) sin perforar otra vez.
- **Mostrar la ruta en la chapa** (Ctrl+R). Dibuja el recorrido de corte, los desplazamientos en vacío (discontinuos, en naranja) y los puntos de perforación.
- **Simular** (F6). Reproduce el trabajo sobre las chapas: lo cortado se ilumina, el cabezal se mueve y las piezas aparecen a todo color cuando quedan sueltas.
  - **Mapa de calor** (botón de la llama en la barra de simulación, o Ctrl+Mayús+H). Cada milímetro cortado calienta la chapa a su alrededor, cada perforación la calienta mucho en un punto, y el calor se va con el tiempo (en unos 20 s de máquina se queda en la mitad). Lo frío es transparente y lo caliente pasa de rojo a naranja, amarillo y blanco.
  - El mapa sirve para ver dónde se concentra el calor y cómo lo reparte el orden «Repartir el calor por la chapa». En el ejemplo grande, a mitad de la primera chapa, el punto más caliente baja de 7 a 5.
  - La barra bajo la vista tiene:
  - en la fila de arriba, reproducir y pausar (Espacio), la línea de tiempo para ir a cualquier momento, el reloj y cerrar (Esc);
  - en la de abajo, la chapa en curso y lo que queda de simulación a la velocidad elegida, la velocidad, el mapa de calor y los ajustes.
- **Velocidad de la simulación.** De ×0,1 (cámara lenta) a ×3000. ×1 es el **tiempo real** de la máquina: la simulación dura lo mismo que el corte.
  - El deslizador se engancha en ×1 al pasar cerca.
  - El botón de la velocidad («Tiempo real», «×0,25 lento», «×48»…) abre un menú: ×0,1, ×0,25, ×0,5, tiempo real, ×2, ×5, ×10, ×50, ×200 y ×1000, más «cada chapa en unos 30 s» y «todo el trabajo en unos 30 s».
  - Teclas: **+** dobla la velocidad, **−** la reduce a la mitad y **1** pone el tiempo real.
  - En tiempo real el botón se resalta. En cámara lenta, las chispas también van más despacio.
  - La velocidad elegida se recuerda para la próxima simulación. Al principio, todo el trabajo dura unos 30 s.
- **Ajustes de la simulación.** Un panel sobre la vista para cambiar en directo la velocidad de corte y en vacío, la perforación y la entrada. El plan se rehace sin parar la simulación: sigue desde el mismo punto del trabajo, y el tiempo y el coste del bloque se actualizan. Desde el mismo panel se activa la máquina y se elige la cámara: todas las chapas, la chapa en curso o seguir el cabezal.
- **La máquina.** Una cortadora de pórtico de ejemplo dibujada sobre la chapa que se está cortando, vista desde arriba. Tiene la bancada con sus lamas, los raíles, el pórtico que se mueve en X y el carro con la boquilla que se mueve en Y. Cada tipo de máquina tiene su color en el carro y su efecto:
  - el láser de fibra suelta chispas finas y amarillas;
  - el CO₂, menos chispas y más rojas;
  - el plasma, un arco azulado con muchas chispas largas;
  - el oxicorte, una llama naranja que crece y respira mientras precalienta en la perforación;
  - el chorro de agua, una niebla azul;
  - la fresadora, virutas y una fresa que gira;
  - la cuchilla, una hoja que apunta hacia donde avanza, sin chispas.

  Cuando una chapa termina, la máquina pasa a la siguiente.
- **Trocear el esqueleto** (Corte › *Trocear el esqueleto*, Ctrl+Mayús+X, o la ficha *Esqueleto*; el tamaño de los trozos en Corte › *Trozos del esqueleto* o con clic derecho en la ficha: de 150 a 1000 mm). Después de las piezas, el esqueleto que queda de la chapa se corta en trozos, para sacarlo de la mesa a mano o que caiga entre las lamas, en lugar de una rejilla grande y cortante. Son líneas rectas en los dos sentidos que se paran antes de cada pieza (a media separación, o al ancho de corte si es mayor) y nunca cruzan el retal (llegan hasta la línea de retal, o hasta las piezas). Cada trozo es un corte con su perforación, y entra en el tiempo, el coste, la simulación y el programa («troceado del esqueleto» en los comentarios, capa SKELETON en el DXF por chapa). Se guarda en el proyecto.
- **Línea de retal** (Ctrl+Mayús+R, o el botón Retal). En cada chapa donde sobran al menos 50 mm, marca el retal aprovechable (en verde rayado, con su tamaño) y añade al final del trabajo un corte recto de borde a borde que lo separa. La línea queda tan lejos de las piezas como la separación entre ellas, y nunca más cerca que el ancho de corte. El corte entra en el tiempo, el coste, la simulación y el G-code (comentado como «linea de retal»). También va en el DXF, en la capa REMNANT. El bloque Resultado dice siempre cuánto retal queda en la última chapa, aunque la línea esté desactivada.
- **Líneas de plegado** (Corte › *Grabar las líneas de plegado*, activado de entrada). Las líneas de plegado y de marcado que trae una pieza de su DXF se graban antes de cortar, a la potencia y velocidad de grabado y en la misma pasada que los números, para que el de la plegadora las encuentre en la pieza. Giran y se mueven con la pieza, se ven discontinuas en la vista y en rojo en la hoja de taller, van al DXF exportado en la capa BEND, y se guardan en el proyecto, en la lista de piezas SVG y en las piezas simétricas.
- **Grabar el número de cada pieza** (Ctrl+Mayús+G, o el botón Grabar). Antes de cortar nada, con la chapa aún entera, la máquina graba en cada pieza su número: el mismo de la hoja de taller y de las etiquetas.
  - El número va en el punto más holgado de la pieza, entre 2,5 y 8 mm de alto según quepa. Las piezas demasiado pequeñas no se graban.
  - El grabado se hace a la potencia y velocidad de grabado de la máquina. En el G-code va primero, con `M3 S…` a esa potencia y `S1000` al acabar para volver a la potencia de corte.
  - Entra en el tiempo, el coste y el gráfico de tiempos. En la ruta se ve en azul celeste. En la simulación, la máquina graba primero, sin chispas, y luego corta.
- **Lista de piezas y costes (CSV, Excel)…** Exporta una fila por pieza con su número, nombre, unidades pedidas y colocadas, ancho, alto, área, peso, coste de material y de corte por unidad, precio por unidad, total y chapas en que está. Al final van los totales, el material, la máquina y el tiempo. Con el sistema en español, usa punto y coma y coma decimal, como espera Excel, y se abre con los acentos bien.
- **Etiquetas con código de barras (PDF)…** Etiquetas adhesivas en hojas A4 de 3 × 8 etiquetas de 70 × 37 mm (el formato Apli 1273 / Avery 3474). Se puede sacar una por cada pieza cortada o una por cada tipo de pieza.
  - Cada etiqueta lleva el número de la pieza con su color, el nombre, el tamaño, la chapa y la unidad (o la cantidad y las chapas), el trabajo y el material.
  - Abajo va un código de barras Code 128, por ejemplo `P12-C3-07` (pieza 12, chapa 3, unidad 7), que lee cualquier lector.
- **Hoja de taller (PDF)…** (Ctrl+T, o el botón Taller). Es un PDF A4 apaisado para el operario de la máquina:
  - **Primera página:** el trabajo y la fecha; la máquina, el material y los ajustes de corte (avance, perforación, entrada, ancho de corte y microuniones); una tabla de chapas con piezas, perforaciones, metros de corte, tiempo y retal; y la lista de piezas con el número que llevan en los dibujos y en qué chapas están. Además, unas casillas para comprobar antes de empezar.
  - **Una página por chapa:** el dibujo a escala con las piezas numeradas, los puntos de perforación, el inicio del programa, las microuniones, el retal y el origen de la máquina; la lista de piezas a recoger con sus cantidades; y casillas de control con espacio para el operario y la fecha.
- **Exportar G-code…** (Ctrl+G). Escribe el programa con el **postprocesador** de la máquina (ver abajo). Con el de serie, «Genérico ISO», es un programa RS-274 en mm y coordenadas absolutas, con el origen en la esquina inferior izquierda de la chapa. Usa M3/M5 para encender y apagar, G4 para esperar la perforación y M0 para cambiar de chapa. No usa G41/G42: si hay ancho de corte, el recorrido ya va compensado. Si hay piezas que se solapan, avisa antes. La extensión del fichero es la del postprocesador (.nc, .gcode, .ngc, .tap, .mpf, .plt…).

- **Presupuesto…** (Ctrl+P). La tabla separa en cada pieza su parte de material y de corte. Si algún dato se sale de lo normal, un aviso lo señala: más de 30 €/kg, una densidad mayor que la de cualquier metal, un coste de máquina desorbitado… Así un error al teclear no pasa desapercibido. Diálogo con el trabajo y el material: hay siete materiales típicos con su densidad, espesor y precio por kg orientativos. Se elige si se cobran las chapas enteras o solo lo ocupado (el retal se guarda) y el margen comercial. Muestra al momento el peso y coste del material, el tiempo y coste de corte, el total y una tabla con el precio de cada pieza. El material se reparte entre las piezas por superficie, y el corte por el tiempo que la máquina dedica a cada una. **Exportar PDF…** genera un presupuesto A4: resumen, desglose, tabla de piezas y un dibujo de cada chapa con las piezas numeradas como en la tabla. Los ajustes se recuerdan. Con un **precio por pliegue**, el presupuesto suma la plegadora: tantos pliegues por pieza a ese precio, en una columna de la tabla, en el total y en el PDF (y una línea en el CSV). La **hoja de taller** dice cuántos pliegues llevan las piezas cortadas y, en la lista, los de cada pieza.

### Resultado e informe

La barra bajo la vista muestra las piezas colocadas frente a las pedidas, las chapas usadas, la densidad, el tiempo y el coste de máquina, las entradas y la hora de fin. El **Informe** (F7) cuenta el resto con palabras: la longitud ocupada en la última chapa, el retal, el tiempo de cálculo, los avisos (piezas que no caben, solapes, anidado desactualizado), los metros de corte y los programas, con el tiempo de máquina de cada chapa. Su botón **Exportar** (y el ribbon) tiene todas las exportaciones. **Exportar DXF…** (Ctrl+Mayús+E) guarda las chapas, una al lado de otra, para cualquier programa de CAD. Va en mm, con Y hacia arriba, y en capas: SHEETS, MARGIN, PARTS, HOLES y LABELS (los nombres de las piezas). **Exportar SVG…** guarda lo que se ve en pantalla, sea del anidado o de la colocación manual, en mm.

Las unidades del SVG se tratan como milímetros. La lógica de la colocación en pantalla está en `apps/gui/ManualLayout.*`, y la del hueco libre más cercano en `Placement::nearestFreePosition` del motor, con tests en `tests/test_manual_placement.cpp`.

### Postprocesadores

Cada control CNC entiende el G-code a su manera: unos quieren números de línea, otros comentarios con `;` en vez de paréntesis, el plasma enciende con M07 y no con M3, Fanuc empieza con `%` y un número de programa, Siemens espera con `G4 F`, un plóter no habla G-code sino HP-GL… El **postprocesador** traduce el plan de corte de Nestalis al dialecto exacto de cada máquina. El plan (orden, entradas, microuniones, grabado, retal) es el mismo; cambia cómo se escribe.

**Corte › Postprocesadores…** (Ctrl+Mayús+O, o el botón del ribbon) abre la lista. A la derecha se ve en directo el programa que saldría para el trabajo actual.

| Postprocesador | Extensión | Lo que cambia |
|---|---|---|
| Genérico ISO (RS-274) | .nc | El de siempre: sale exactamente el mismo programa que antes. |
| GRBL 1.1 · láser | .gcode | Comentarios con `;`, láser en modo dinámico `M4 S…` (potencia 0–1000), sin esperas: GRBL ya perfora al encender. |
| LinuxCNC / QtPlasmaC | .ngc | Programa entre `%`, `G64 P0.05` (tolerancia de trayectoria), arcos G2/G3, acaba en M2. |
| Mach3 / Mach4 · plasma | .tap | Números de línea, 4 decimales, arcos. |
| Hypertherm EDGE Pro / Phoenix · plasma | .txt | Antorcha con M07/M08, códigos de dos cifras (G01), arcos y **compensación en la máquina (G41/G40)**. |
| Fanuc · láser industrial | .nc | `%` y número de programa `O1000`, números de línea, `G04 X` en segundos, decimales fijos, arcos, M30. |
| Siemens Sinumerik | .mpf | Comentarios con `;`, `G71` (mm), espera con `G4 F`. |
| Fresadora CNC (con eje Z) | .nc | Husillo a sus rpm, sube a Z de seguridad en vacío, baja a la profundidad (`-18.5`), deja **microuniones como puentes** a menos profundidad en vez de apagar. |
| ESSI · plasma y oxicorte (Esab, Messer, Burny, Koike…) | .esi | No es G-code: códigos numéricos ISO 6582 (7/8 antorcha, 29/38 compensación en el control, 5/6 rápido) y movimientos incrementales en décimas de mm, arcos `+dx+dy+i+j±`, un fichero por chapa. |
| Plasma EIA · Fangling, Start y similares | .cnc | M07/M08, G41/G40 en el control, G02/G03, sin comentarios ni espera (perfora el control). |
| MASSO · plasma | .nc | M03/M05, `G04 P` en milisegundos, arcos. |
| Fagor 8055 | .nc | Comentarios con `;`, números de línea hasta N9999, `G71`, `G04 K` en centésimas de segundo, arcos. |
| Marlin · láser | .gcode | `M3 S…` de 0 a 255, M5 apaga, comentarios con `;`. |
| HP-GL · plóter y cuchilla | .plt | `IN;SP1;PU…;PD…;` en unidades de 1/40 mm, grabado con la pluma 2, **un fichero por chapa**. |

Lo que se puede ajustar en cada uno: extensión, números de línea (desde y paso), comentarios (paréntesis, `;` o ninguno, y solo ASCII), decimales y ceros a la derecha, códigos de dos cifras, invertir Y, inicio y final del programa, número de programa, cómo se enciende y apaga el haz (con `{power}` para la potencia), cómo se graba y se vuelve a la potencia de corte, espera de perforación (`{s}` segundos, `{ms}` milisegundos), arcos y su tolerancia, compensación en la máquina, cambio de chapa, un fichero por chapa, y el eje Z (seguridad, profundidad, puentes, avance de bajada y rpm).

- **Arcos G2/G3.** Los círculos y curvas llegan al motor como polígonos de muchos lados. Con los arcos activados, los tramos que caben en una circunferencia (dentro de la tolerancia, 0,05 mm por defecto) se escriben como un solo G2/G3 con su centro (I, J). El programa es mucho más corto y la máquina va más suave por las curvas.
- **Compensación en la máquina (G41).** Muchos controles de plasma prefieren compensar ellos el ancho de corte, para ajustarlo en el panel cuando la boquilla se gasta. Con esta opción, el programa lleva el contorno a medida y `G41 D1` … `G40`; el sentido del corte ya es el que espera G41.
- **Cualquier máquina.** Arriba a la izquierda hay dos caminos. **Buscar mi máquina…**: escribe el fabricante de la máquina o de su control (46 fabricantes y controles: Bystronic, Trumpf, Bodor, Hypertherm, ESAB, Messer, Fangling, Fagor, Fanuc, Siemens, GRBL, Ruida, OMAX, Weihong, Zünd…) y te dice qué postprocesador le va y cómo le llega el programa; a las que solo se programan con el software del fabricante les va el DXF de cada chapa, y lo dice. **Aprender de un programa…**: abre un programa que la máquina ya ejecute (de su fabricante, de otro CAM o hecho a mano) y Nestalis crea un postprocesador que escribe igual: comentarios, números de línea (N0010, vuelta a empezar en N9999), decimales, ceros y punto decimal, códigos de dos cifras, espacios, unidades, absolutas o incrementales, arcos con I J desde el inicio, I J absolutos o R, los códigos de encender y apagar y lo que va alrededor (bajar la antorcha, un gas), el grabado, la espera (segundos, milisegundos o centésimas), la compensación en el control, inicio, preparación y final, la parada entre chapas y, en fresadoras, el eje Z. También programas ESSI, HP-GL y DXF. Enseña lo que ha encontrado y lo que el programa no mostraba.
- **Leer un manual…** (Corte › Postprocesadores): abre el manual de programación del control (PDF o texto). Nestalis encuentra lo que dice sobre los comentarios, la espera y su unidad, los milímetros, el centro de los arcos, los números de línea, los códigos que encienden y apagan el haz y el marcador, la compensación de sangría, el final del programa, la parada entre chapas, el número de programa y la extensión, y enseña cada hallazgo **con su página y las palabras del manual**; marcas lo que esté bien y se crea un postprocesador propio. Las reglas lo leen siempre; un **modelo de IA en tu ordenador** encuentra mucho más, si eliges uno en *Modelos de IA…*: Qwen3.5 (2B, 4B, 9B), Phi-4-mini, SmolLM3 o Gemma 4, cada uno con su explicación, lo que ocupa, la memoria que necesita y su licencia; se descarga una vez y después funciona sin Internet, y el manual no sale del ordenador. También sirve un servidor que ya uses (Ollama, LM Studio, llama-server). El modelo solo puede señalar lo que dice el manual: una respuesta cuyas palabras no están en el manual se descarta. Detalles en [AI.md](AI.md).
- **Comprobado siempre.** Nestalis escribe el programa, lo vuelve a leer como lo leería la máquina y lo compara con el plan de corte: cada contorno se enciende donde empieza, se corta y graba la misma longitud, en el mismo sitio, el haz queda apagado al final y para entre chapas. La ventana lo enseña en directo, en verde o en rojo, y *Exportar G-code* avisa antes de escribir un programa que no pasa.
- **Pestañas.** Formato (también cifras de los números de línea, vuelta a empezar, punto decimal, espacios y finales de línea CR LF), Movimientos (mm o pulgadas, absolutas o incrementales, centro de los arcos, palabras modales, unidad ESSI), Haz (también el código propio para acabar un trazo de grabado y `{cs}` centésimas), Programa, **Eventos** (líneas al empezar y acabar cada chapa, antes de encender y después de apagar, aparte para agujeros, agujeros pequeños más despacio; con variables como `{material}`, `{thickness}`, `{sheet}`, `{part}`, `{x}` `{y}`) y Eje Z. La referencia completa está en [POSTPROCESSORS.md](POSTPROCESSORS.md).
- **Los de serie no se tocan.** Para cambiar uno, **Duplicar** crea una copia editable. Las copias se pueden **borrar**, **exportar** e **importar** como `.json` (botón «…») para pasarlas a otro ordenador.
- **Cada máquina tiene el suyo.** En el diálogo de la máquina hay un campo «Postprocesador (control de la máquina)». Al elegir una máquina típica se propone el que le va: GRBL para el CO₂, Mach3/Mach4 para el plasma, fresadora para la fresadora, HP-GL para la cuchilla y el genérico ISO para el resto. Si tu control es Hypertherm, Fanuc, Sinumerik o LinuxCNC, elígelo en la lista. **Usar en esta máquina** lo asigna desde la lista. El bloque Corte dice qué programa sale («Programa: Fanuc · láser industrial (.nc)»).
- **Va en el proyecto.** Se guarda qué postprocesador usa la máquina; si es uno propio, el proyecto lleva una copia y, al abrirlo en otro ordenador que no lo tiene, se importa.

El código está en el motor (`include/nestalis/PostProcessor.hpp`, `src/PostProcessor.cpp`) y la ventana en `apps/gui/PostDialog.*`. `CutPlanner::gcode` sigue existiendo y ahora usa el genérico ISO.

### Cómo llega el programa a la máquina

En un taller, el programa casi nunca se «retransmite» a la máquina mientras corta. Lo normal es esto: el programa de nesting (como Nestalis) escribe el programa con el postprocesador del control; el programa llega al control por una carpeta compartida en red, por una memoria USB o, en máquinas antiguas, por un cable serie (DNC); y el operario lo carga en el control, coloca la chapa, comprueba el origen y arranca. Muchos láseres de fibra con control propio (CypCut y similares) ni siquiera cargan G-code: importan un DXF y ponen ellos las entradas y la compensación. La retransmisión línea a línea es lo propio de controles GRBL: láseres de diodo y CO₂, fresadoras pequeñas, plasmas de taller pequeño.

Nestalis cubre los dos casos: **Enviar a la máquina** para el taller, y **Conectar con la máquina** para GRBL.

### Enviar a la máquina

**Corte › Enviar a la máquina** (F9, o el botón Enviar). Deja los programas del trabajo en la carpeta de la máquina, con el postprocesador de su control y con su nombre, listos para cargarlos allí:

- **La carpeta de cada máquina** (Corte › Máquina… › Salida de programas): la carpeta compartida que lee el control, o la memoria USB. La primera vez que se envía la pide y la recuerda; si no está (el ordenador de la máquina apagado, el USB sin conectar), lo dice y deja elegir otra.
- **Nombres de los programas,** con una plantilla: `{trabajo}`, `{ot}`, `{cliente}`, `{material}`, `{espesor}`, `{maquina}`, `{fecha}`. Por ejemplo `{ot}_{cliente}_{espesor}` da `2024-118_Talleres_Garcia_2mm.nc`. Se quitan acentos, espacios y símbolos para que cualquier control los acepte; con un programa por chapa se añade `_chapa1`, `_chapa2`… **Nombres de 8 caracteres** deja solo mayúsculas y números (`20241181.PLT`), como piden algunos controles antiguos. El diálogo muestra un ejemplo al momento.
- **No pisa nada sin preguntar.** Si en la carpeta ya hay un programa con ese nombre, avisa (la máquina podría estar cortándolo) y pregunta si reemplazarlo. Los ficheros se escriben enteros o no se escriben.
- **Con la hoja de taller,** si se quiere: el PDF va junto a los programas, y dice qué programa se carga para cada chapa.
- Al terminar dice qué ficheros ha dejado y qué hacer en la máquina, con un botón para abrir la carpeta. Queda en el registro de trabajos.

La conexión en directo de abajo sigue igual; su modo «Carpeta» usa los mismos nombres.

**DXF por chapa** (postprocesador «DXF por chapa · CypCut y controles con su propio CAM»). Para los controles que importan un dibujo en lugar de un programa: un DXF por chapa con las piezas tal como van colocadas, en mm y con el origen abajo a la izquierda, sin entradas ni compensación (las pone el control), con las microuniones sin dibujar y en el orden de corte de Nestalis. Capas PARTS, HOLES, ENGRAVING y REMNANT. El visor lo abre también.

### Datos del trabajo

**Archivo › Datos del trabajo…** (Ctrl+I, o el botón Trabajo): orden de trabajo, cliente, nombre del trabajo, fecha de entrega y notas para el operario. Todo opcional, y va en el proyecto.

- Se ven encima de las chapas: «OT 2024-118 · Talleres García · entrega 04/12 · 5 chapas de…».
- Van en la cabecera de los programas (`(Nestalis - OT 2024-118 - Talleres Garcia - …)` (en el idioma elegido)), en sus nombres (con la plantilla de la máquina), en las etiquetas (OT y cliente) y en el registro de trabajos (columnas OT y Cliente, y en el CSV).
- En la **hoja de taller:** la orden, el cliente y la entrega arriba; las notas para el operario en un recuadro que se ve; y en cada chapa, el programa que hay que cargar para ella.
- **Colada / lote** del material, para la trazabilidad (EN 1090, certificado EN 10204 3.1): el número de colada que trae el certificado de la chapa. Va en la hoja de taller, en las etiquetas de cada pieza (junto al material), en la cabecera de los programas (`colada C-48213`) y en el registro de trabajos, así cada pieza cortada se puede seguir hasta su chapa.

### Conexión con la máquina

**Corte › Conectar con la máquina…** (Ctrl+Mayús+K, o el botón Conectar). Manda el trabajo a la máquina real en directo, sobre todo a controles GRBL. La ventana no es modal: se puede seguir trabajando mientras la máquina corta. Hay cinco formas de conectar:

| Conexión | Para qué |
|---|---|
| **Carpeta** (red o memoria USB) | La forma más universal: Nestalis deja el programa en la carpeta que lee la máquina (una carpeta compartida, un pendrive). Sirve con cualquier control y cualquier postprocesador. El fichero se llama como el proyecto, con la extensión del postprocesador; con «un fichero por chapa», uno por chapa (`_chapa1`, `_chapa2`…). |
| **USB / puerto serie** | Controles GRBL (láser de diodo y CO₂, fresadoras pequeñas, plasmas de hobby). Se elige el puerto (COM3, /dev/ttyUSB0…) y la velocidad (115200 por defecto). Usa el puerto serie del sistema directamente, sin librerías extra. |
| **Red (TCP)** | Controles GRBL con Ethernet o WiFi (FluidNC, grblHAL, ESP32), o un puerto serie compartido en red. Dirección y puerto (23 por defecto). |
| **Cable serie DNC** | Controles industriales con RS-232 (Fanuc, Siemens, Heidenhain, mesas de plasma…), sobre todo los que no tienen red ni USB. Ver abajo. |
| **Máquina virtual** | Un GRBL simulado dentro de Nestalis, para probar todo sin máquina: responde como uno de verdad, se mueve a la velocidad del programa (o ×10… ×2000 más rápido) y se para en cada cambio de chapa. |

Con GRBL (serie, red o virtual):

- **Enviar trabajo** manda el programa línea a línea con **control de flujo por caracteres**, como los programas de envío habituales: llena el búfer de 127 bytes de GRBL sin desbordarlo, así la máquina no se queda esperando entre líneas. Una barra dice cuántas líneas lleva.
- **Pausa** (`!`), **Seguir** (`~`), **Parar** (reinicio suave, para en seco y apaga), **Ir al origen** (`$H`) y **Desbloquear** (`$X`). En cada cambio de chapa (M0) la máquina se queda en pausa; al cargar la chapa nueva, **Seguir**.
- **Posición en directo.** Nestalis pregunta a la máquina dónde está cinco veces por segundo. En la ventana se ven X e Y y el estado («Cortando», «En pausa», «Alarma»…), y en la vista sale una **cruz roja «Máquina real»** en la chapa que está cortando, en su posición. La barra de estado de la ventana principal también dice el estado y la línea por la que va, aunque la ventana de conexión esté cerrada.
- **Consola.** Todo lo que se manda y responde la máquina, con los errores y alarmas de GRBL explicados en español («error:20: código que GRBL no conoce»). Abajo se pueden escribir órdenes sueltas (`$$`, `G0 X0 Y0`…).
- **Cuánto queda y en qué chapa.** Debajo de la barra: «Chapa 2 de 5 · quedan 12 min de máquina» (con la máquina virtual, también cuánto es eso a su velocidad). GRBL confirma cada línea al meterla en su memoria de movimientos, bastante antes de ejecutarla; por eso Nestalis no cuenta líneas, sino que busca la posición real de la máquina en el recorrido del programa. Así la chapa y el tiempo son los de verdad, y la cruz de la vista no salta a la chapa siguiente antes de tiempo.
- **Cambio de chapa.** Cuando la máquina ha terminado una chapa y espera en el M0, lo dice claro: «Chapa 1 de 5 terminada: carga la chapa 2 y pulsa Seguir».
- **Comprobación antes de enviar.** Si el postprocesador de la máquina no es GRBL (Fanuc con `O1000`, Hypertherm con M07, HP-GL…), la ventana avisa y no lo envía: GRBL lo rechazaría a mitad de trabajo. El botón **Usar GRBL** cambia el postprocesador de la máquina. Por carpeta se puede mandar cualquier postprocesador.

Desde el visor de programas se puede enviar también un programa cualquiera, tal cual (ver abajo).

**DNC por cable serie.** Muchos controles industriales, sobre todo los anteriores a la red y al USB, reciben el programa por un cable RS-232. No va línea a línea como GRBL: se manda el programa entero, como texto, y el control frena al emisor cuando se le llena la memoria. Así lo hace Nestalis:

- **Puerto, baudios y formato** como diga el control en sus parámetros de comunicación: 9600, 4800… y 8N1, 7E2 (lo típico de Fanuc), 7E1 u 8N2.
- **Control de flujo XON/XOFF:** cuando el control envía XOFF, Nestalis espera; con XON sigue. Envía al ritmo del cable, sin adelantarse, para que el control llegue a tiempo de frenarlo.
- **Esperar a que el control lo pida:** en la máquina se pone el modo EDIT y se pulsa LEER (READ); el control manda XON y entonces empieza el envío. Mientras, la ventana dice «Esperando a que el control pida el programa».
- **«%» al principio y al final**, si no los lleva ya; líneas con CR LF; solo ASCII (los acentos de los comentarios se quitan, que los controles antiguos no los entienden).
- Barra de bytes enviados y botón Parar. Un DXF no se manda por cable. Queda en el registro de trabajos («Enviado por cable»).
- El programa es el de su postprocesador (Fanuc, Sinumerik, Hypertherm…), entero; desde el visor se puede mandar cualquier otro.

La conexión elegida y sus datos se recuerdan. El código está en `apps/gui/MachineLink.*` (puerto serie, TCP, máquina virtual y protocolo GRBL) y `apps/gui/ConnectionDialog.*`.

### Visor de programas CNC

**Corte › Visor de programas CNC…** (Ctrl+Mayús+V, o el botón Visor), o **Archivo › Abrir programa CNC…**. También se abre al abrir o arrastrar a la ventana un `.nc`, `.gcode`, `.ngc`, `.tap`, `.mpf`, `.cnc`, `.iso` o `.plt`.

Lee un programa de máquina, sea de Nestalis o de cualquier otro programa, y lo dibuja tal como lo haría la máquina: el corte, el grabado, las microuniones, los movimientos en vacío y las perforaciones, chapa por chapa (cada M0 es una chapa nueva), con el origen de la máquina marcado. Al abrirse muestra el **programa de este trabajo** con el postprocesador de la máquina.

- **Lo que dice del programa:** tiempo estimado (con la velocidad en vacío de la máquina), metros de corte, grabado, microuniones y en vacío, perforaciones, esperas, chapas, líneas, arcos y lo que ocupa. Avisa si se sale de la chapa del trabajo, si corta por debajo del origen o si no corta nada (por ejemplo, porque falta el código que enciende el haz).
- **Lo que no entiende,** línea a línea: «línea 7: G73 no se conoce». Un clic en el aviso lleva a esa línea.
- **Código y dibujo enlazados.** Un clic en una línea del programa marca su movimiento en el dibujo, y un clic en un trazo del dibujo lleva a su línea.
- **Reproducción** (Espacio) con línea de tiempo, en tiempo real, ×5…×500 o todo en unos 30 s. El cabezal recorre el programa, lo hecho se ilumina y el listado sigue la línea en curso.
- **Ver todas las chapas o una.** Rueda para acercar, arrastrar para mover y doble clic para verlo todo.
- **Enviar a la máquina** manda ese programa tal cual por la conexión: a la carpeta de la máquina o a un GRBL por USB, red o la máquina virtual.

También abre el DXF por chapa (sin tiempo: el orden y las velocidades los pone el control). Entiende el G-code de los controles habituales: G0/G1/G2/G3 (centro con I J o radio R), G4 en segundos o milisegundos (`P`, `X` de Fanuc, `F` de Sinumerik), pulgadas (G20/G70), coordenadas relativas (G91), números de línea, `%`, números de programa y comentarios con paréntesis o `;`. El haz se enciende con M3/M4 (o M07/M08 de las antorchas, y M09/M10 del marcador de plasma); una potencia S baja es grabado; con eje Z, corta por debajo de Z 0. También entiende HP-GL: PU/PD, PA/PR y plumas (la 2 graba).

El lector está en el motor (`include/nestalis/ProgramReader.hpp`, `src/ProgramReader.cpp`): es la otra mitad del postprocesador. El visor está en `apps/gui/ProgramViewer.*`.

### Chapas cortadas, gráfico del registro y planos de piezas

**Chapas cortadas** (Corte › *Marcar la siguiente chapa como cortada*, Ctrl+Mayús+C, o clic derecho sobre una chapa): para seguir el trabajo en el taller. Una chapa marcada se ve en gris con un sello «✓ CORTADA»; la cifra *Chapas* dice «✓ 3 / 7» y su ayuda, las piezas cortadas. Las marcas se guardan en el proyecto (`chapasCortadas`), así que el trabajo se puede cerrar y retomar; un anidado nuevo las borra. Al marcar la última chapa, el trabajo pasa al registro de trabajos («Todas las chapas marcadas como cortadas»), una sola vez.

**Gráfico del registro**: el registro de trabajos muestra los últimos 12 meses, con las horas de máquina de cada mes (barras) y su coste (línea).

**Planos de piezas (PDF)…** (Archivo › Exportar, Documentos, o clic derecho en una pieza › *Plano de esta pieza*): un plano acotado de cada pieza en una hoja A4, para el cliente, para calidad o para el archivo. La pieza va a una escala normalizada (1:1, 1:2, 1:5, 2:1…) que llena la hoja, con su ancho y alto totales, sus agujeros numerados con una **tabla de posiciones** desde la esquina inferior izquierda y sus diámetros (los redondos se reconocen como tales: «4 × Ø9»), sus líneas de plegado con sus ángulos y un **cajetín** con la pieza, el material, el espesor, la cantidad, el pedido, el cliente, el peso, la longitud de corte, la medida, el área, la fecha, la escala y la hoja.

### Registro de trabajos

**Archivo › Documentos › Registro de trabajos…** (Ctrl+Mayús+J, o el botón Registro). Cada trabajo que sale hacia la máquina se apunta solo:

- al **exportar** el programa (`Fichero proyecto.nc`, «Exportado»);
- al dejarlo en la **carpeta** de la máquina («Dejado en la carpeta»);
- al **enviarlo** por USB, red o a la máquina virtual, cuando acaba: «Terminado», o cómo paró («Parado en la línea…», una alarma).

De cada uno guarda la fecha, el trabajo (y su proyecto, para volver a abrirlo con un doble clic), el material y su espesor, la máquina, el postprocesador, las chapas, las piezas, el tiempo de máquina y su coste. Se puede filtrar por mes y buscar por texto; abajo salen los totales de lo que se ve (trabajos, chapas, horas, coste y cuántos no terminaron). **Exportar CSV…** lo saca para Excel, y se pueden borrar entradas o vaciarlo. Se guarda en `registro.json`, en la carpeta de datos de Nestalis del usuario.

Cómo se decide la ruta (`CutPlanner` en `src/CutPlan.cpp`):

1. **Primero lo de dentro.** Un contorno que está dentro de otro se corta antes: los agujeros antes que el contorno de su pieza, y una pieza anidada en el agujero de otra antes que ese agujero. Si no, la pieza de dentro caería o se movería al quedar suelta.
2. **El más cercano.** De los contornos que ya se pueden cortar va el más cercano al cabezal, y se entra por su vértice más próximo.
3. **Entrada desde el retal.** Cada contorno empieza con un tramo corto por la bisectriz de la esquina, desde fuera de la pieza o desde dentro del agujero, para que la marca de la perforación no quede en la pieza. Nunca es más larga que la separación entre piezas, ni que un cuarto del agujero.
4. **Sentido.** Los contornos exteriores se cortan en sentido horario y los agujeros en antihorario (vistos en la máquina). Así el retal queda siempre a la izquierda del recorrido, como espera la compensación G41.

### Números con punto o con coma
Las cifras que se ven (medidas, porcentajes, tiempos, coordenadas) se escriben como en el idioma del programa: «73,6 %» en español, alemán y francés, «73.6 %» en inglés y chino.


Todos los campos numéricos aceptan «1.5» y «1,5» como uno y medio. Qt, con Windows en español, tomaba el punto por separador de miles: «1.20 €/kg» se convertía en 120 €/kg, y los presupuestos salían cien veces más caros. En los campos sin decimales, como las velocidades en mm/min, «4.500» se lee como 4500.

### Aspecto

Todo lo visual está en `apps/gui/Theme.hpp/.cpp` y `apps/gui/theme/nestalis.qss`: estilo Fusion de Qt, dos paletas (**oscura** y **clara**) con los colores como `@tokens` en la hoja de estilos, e iconos dibujados en código. El tema se cambia con el botón **Tema** del ribbon (sol o luna) o en **Ver → Tema**, y se recuerda entre sesiones. (El botón repetido que había junto al logo se ha quitado: con el del ribbon basta.) En Windows la barra de título sigue al tema.

Tipografía: en Windows se usa **Segoe UI**, la fuente del sistema, que está ajustada para ClearType y se ve nítida a tamaños pequeños. En los demás sistemas se usa [Inter](https://rsms.me/inter/), integrada en el ejecutable (licencia OFL 1.1, en `apps/gui/theme/Inter-LICENSE.txt`).

### Línea de órdenes (sin ventana)

Para automatizar: el ERP deja una lista de piezas en una carpeta, un script llama a Nestalis y en la carpeta de salida aparece todo listo para el taller.

```
Nestalis --batch pedido.csv --out salida --sheet 3000x1500 --time 60 --machine "Plasma"
```

- **Entrada:** una lista de piezas (CSV, como en «Importar lista de piezas»), un dibujo SVG o DXF, o un proyecto `.nestalis` (que se vuelve a anidar si se le cambia algo o con `--nest`).
- **Opciones:** `--sheet ANCHOxALTO` (mm), `--margin`, `--spacing`, `--time` (segundos de optimización), `--machine` (una máquina del taller o una típica, por su nombre o parte de él), `--sets N` (N conjuntos: todas las cantidades por N), `--labels` (también las etiquetas), `--lang` (idioma de los documentos y mensajes). Lo que no se diga es lo de la última sesión del programa.
- **Salida**, en la carpeta: el proyecto, los programas de la máquina (con su postprocesador y la plantilla de nombres, como «Enviar a la máquina»), la hoja de taller en PDF, la lista de piezas en CSV y un resumen en JSON (`*_summary.json`, con claves en inglés para los scripts: `partsRequested`, `partsPlaced`, `fillersLeft`, `urgentSheets`, `sheets`, `utilization`, `machineSeconds`, `machineCost`, `files`…). Queda apuntado en el registro de trabajos.
- **Código de salida:** 0 todo colocado y escrito; 2 alguna pieza no cabe; 1 error (lo dice en una línea). No abre ninguna ventana ni pregunta nada, y no deja copia de recuperación.
- En Windows, para esperar a que termine desde una consola: `start /wait Nestalis.exe --batch …` (o `Start-Process -Wait` en PowerShell). En Linux funciona también sin pantalla (servidor).
- `Nestalis --help` lista todas las opciones y `Nestalis --version` dice la versión.

### Idiomas

Nestalis está en **español, inglés, alemán, francés y chino**. El idioma se elige en **Ver → Idioma** o con el botón **Idioma…** del grupo Ayuda del ribbon; se aplica al volver a abrir el programa (Nestalis ofrece reiniciarse en ese momento, guardando antes el proyecto si hace falta). La primera vez se usa el idioma del sistema si está entre esos cinco, y si no, inglés. Para una sola sesión: `Nestalis --lang de`.

Cambia todo lo que se ve: menús, ribbon, paneles, diálogos, ayudas, mensajes, avisos del visor de programas, nombres y descripciones de los postprocesadores y máquinas de serie, nombres de las piezas de la biblioteca y nombres de archivo propuestos. Los números y las fechas se escriben como en ese idioma (1.234,5 en alemán y español, 1,234.5 en inglés). Los comentarios de los programas CNC (cabecera, chapas, piezas, cambio de chapa) también salen en el idioma elegido, sin acentos, porque los controles antiguos no los aceptan; en chino salen en inglés por la misma razón. Los campos del nombre de los programas tienen nombre en cada idioma (`{job}`, `{trabajo}`, `{auftrag}`, `{travail}`…) y valen todos. Lo que escribe el usuario (nombres de piezas, clientes, notas) no se toca.

Las traducciones están en `apps/gui/i18n/translations.tsv`, que va dentro del ejecutable: una fila por texto, con columnas `en es de fr zh` separadas por tabuladores. La columna `en` es el texto tal como está en el código (`T ("…")`), que está en inglés; `\n` es un salto de línea, `%1`, `%2`… son los datos que se insertan y deben mantenerse, y `&` marca la letra del atajo de teclado. Una celda vacía deja el texto en inglés. Para corregir una traducción basta editar su celda; para añadir un idioma, una columna nueva con su código (por ejemplo `it`) y una línea en `I18n::languages ()` (`apps/gui/I18n.cpp`). Las líneas que empiezan por `#` son comentarios.

El texto chino usa la fuente del sistema (Microsoft YaHei en Windows; en Linux, la que haya instalada, por ejemplo Noto Sans CJK).

### Editor de piezas

- **Polígono**: clic para marcar puntos; se cierra con doble clic, Intro o clic en el primer punto. **Rectángulo** y **Círculo** se dibujan arrastrando.
- Lo primero que se dibuja es el contorno exterior; después el editor pasa solo a **Agujero** (debe quedar dentro del contorno y no pisar otro agujero).
- **Editar puntos**: arrastrar un punto o un contorno entero, doble clic en un lado para añadir un punto, botón derecho para quitarlo. **Borrar** (Supr, o su botón bajo las herramientas) borra lo seleccionado: un punto, un agujero o una línea de plegado.
- **Quitar** (X): un clic en una línea de plegado o en un agujero lo quita; antes, lo que quitaría el clic se ilumina en rojo. El contorno no se quita (para eso está *Borrar todo*); Ctrl+Z recupera lo quitado.
- **Coliso** (O): se arrastra la caja de un agujero alargado; sus extremos redondos van en los lados cortos (una caja cuadrada da un agujero redondo). Medidas exactas: *Forma exacta…*.
- **Medir** (M): dos clics, que se ajustan a esquinas, puntos medios de los lados y centros de agujeros, dan la distancia, ΔX, ΔY y el ángulo; sobre un agujero redondo muestra su diámetro y su centro. Esc lo borra.
- **Pieza aleatoria** genera una pieza válida al azar entre 16 clases (placas, marcos, perfiles en L/T/U/Z, polígonos, estrellas, engranajes, arandelas, bielas, piezas irregulares…) de unos 20 a 300 mm.
- **Abrir pieza…** y **Guardar pieza…** leen y escriben una pieza suelta en SVG.
- Rejilla con ajuste (1 a 50 mm), zoom con la rueda, desplazamiento con el botón central o Ctrl + arrastrar, Ctrl+Z para deshacer.
- **Imán y medidas tecleadas**: el cursor se pega a los puntos del dibujo, al centro de un lado y al centro de un agujero redondo (una marca pequeña dice a cuál). Al dibujar un polígono, **Mayús** deja los lados de 15 en 15° y junto al cursor salen la longitud y el ángulo del lado; o se **teclea** una longitud e Intro (en la dirección del cursor), `X;Y` para el primer punto y `dX;dY` para los siguientes.
- **Forma exacta…** (S): un rectángulo (con las esquinas redondeadas), un círculo, una colisa, un polígono regular o un **círculo de agujeros** (para tornillos) con sus medidas, su ángulo y su centro, como contorno o como agujero, con vista previa.
- **Simetría** izquierda-derecha (H) o arriba-abajo (V); **girar** a la izquierda o a la derecha (Ctrl+← / Ctrl+→) cualquier ángulo: 1, 5, 15, 30, 45, 60, 90, 120, 180° o el que se escriba. Actúan sobre toda la pieza, o sobre el agujero seleccionado con *Editar puntos* (la barra dice cuál).
- **Tamaño…**: ancho y alto de toda la pieza, manteniendo o no sus proporciones (con los agujeros y las líneas de plegado).
- **Esquinas…**: redondea o achaflana todas las esquinas del contorno (hacia dentro y hacia fuera), también las de los agujeros o solo las del agujero seleccionado; el radio se reduce donde un lado es demasiado corto.
- **Repetir…**: copias de un agujero alrededor de un centro (cuántas y en cuántos grados) o en filas y columnas; la vista previa pinta en rojo las copias que no caben, que no se añaden.
- **Línea de plegado** (B): se arrastran las líneas de plegado o de marcado de la pieza. Un **clic en un lado** del contorno (o **L** y luego un clic en el lado) pide una distancia y un ángulo y añade una línea de plegado paralela a ese lado, de borde a borde de la pieza. Se graban antes de cortar, giran y se reflejan con la pieza y se conservan al volver a editarla. Clic derecho, *Quitar* o *Borrar* quitan una. Cada una dice además cómo pliega (ver 3D): las nuevas, 90° hacia arriba.
- **Ver en 3D** (en la columna izquierda). La pieza como sólido junto al dibujo, al día mientras se dibuja. Se gira arrastrando, la rueda acerca hacia donde está el cursor, el botón derecho la desplaza y un doble clic la encuadra. Vistas **Iso**, **Planta**, **Alzado** y **Lado**. En una esquina, los ejes X, Y y Z; bajo el cursor, las **tres coordenadas** del punto de la pieza (X e Y como en el dibujo, Z la altura sobre la cara de abajo de la chapa; el cursor del dibujo 2D también enseña Z 0).
  - **Plegada** la pliega por sus líneas de plegado. El ángulo de cada línea va en la tabla: + hacia arriba (la cara de arriba queda dentro del pliegue), − hacia abajo, 0 solo marcada. Cuentan el **espesor** de la chapa (el del material del trabajo), el **radio interior** de los pliegues y el **factor K** (0,33 de entrada), que fijan cuánto del desarrollo se lleva cada pliegue, como en la plegadora. Si dos líneas se cruzan sobre la pieza, no se pueden plegar todas: se enseña plana y el panel dice por qué.
  - Debajo: medida en X × Y × Z, volumen y peso (con la densidad del material). **Exportar 3D…** guarda el sólido en **STL** (binario) u **OBJ**, para verlo en cualquier programa 3D, imprimirlo o mandarlo a quien lo pliega.
  - Mientras se ve el 3D, la barra sobre el dibujo se queda solo con los iconos.
  - Los ángulos van con la pieza: en el proyecto, en la lista de piezas SVG (`data-plegados`) y en la biblioteca. Las líneas DXF de una capa de plegado llegan con el ángulo que diga el nombre de la capa, con sentido o unidad («BEND_UP_45», «PLIEGUE_ABAJO_135», «FOLD 30DEG»), o a 90° si no lo dice; hacia abajo si el nombre dice DOWN, ABAJO, UNTEN, BAS…; los textos de una capa de plegado («UP 90°») no dan nombre a la pieza. Motor: `Model3D` (`Point3`, `Mesh`, `triangulate`, `extrude`, `fold`, `writeStl`, `writeObj`), `Part::bendAngles`.
- **Cotas** (D): el ancho y el alto de la pieza y el diámetro de cada agujero redondo, sobre el dibujo. Las **flechas** mueven lo seleccionado un paso de rejilla (diez con Mayús).

Una pieza se guarda como un `<path>`: el primer subtrazado es el contorno y los demás los agujeros; `id` es el nombre y `data-cantidad` la cantidad. Unidades en mm.

## Participar

Nestalis se hace con quienes lo usan, y todos son bienvenidos, también en español:

- **¿Algo no funciona?** Ayuda › *Informar de un problema…* escribe un informe con los datos del programa y de tu ordenador: pégalo en una incidencia nueva (un fichero que muestre el problema ayuda mucho).
- **¿Una idea?** Abre una incidencia con el formulario *An idea*: cuenta el trabajo del taller que necesitas hacer.
- **¿Tu idioma?** Ver › Idioma › *Traducir Nestalis…* crea el fichero para rellenar, sin programar ([docs/TRANSLATING.md](TRANSLATING.md)); `python3 tools/i18n_check.py` lo revisa.
- **Código, postprocesadores, ejemplos:** ver [CONTRIBUTING.md](../CONTRIBUTING.md). Los problemas de seguridad, en privado ([SECURITY.md](../SECURITY.md)); todos siguen el [código de conducta](../CODE_OF_CONDUCT.md).
- **Qué ha cambiado:** Ayuda › *Novedades* lo muestra tras cada actualización; todo está en [CHANGELOG.md](../CHANGELOG.md).

**Versiones:** al subir una etiqueta `vX.Y.Z`, GitHub compila y prueba Nestalis en Linux y Windows, compila la versión web y prepara un borrador de versión con el AppImage, el zip de Windows, el sitio web, la página web única y las notas de esa versión sacadas del CHANGELOG (`.github/workflows/release.yml`); al publicarla, la versión web se pone en GitHub Pages (`.github/workflows/pages.yml`). Esas compilaciones conocen la página del proyecto: Acerca de la muestra e *Informar de un problema* abre sus incidencias; en otras compilaciones se indican con `-DNESTALIS_HOMEPAGE=…`, `-DNESTALIS_ISSUES_URL=…` y `-DNESTALIS_DONATE_URL=…`.

## Apoyar a Nestalis

Nestalis es gratuito y lo seguirá siendo: sin versión de pago, sin anuncios, sin cuentas, sin nada reservado. Pero hacerlo cuesta tiempo y herramientas, y hay quien quiere devolver algo. Si Nestalis te resulta útil a ti o a tu taller, *Ayuda › Apoyar a Nestalis…* (o el botón **Sponsor** de este repositorio) lleva a la página para hacerlo. Cada aportación se dedica a mejorar Nestalis, y más deprisa. Contárselo a otros talleres, informar de problemas y traducir ayudan igual.

*Para quien lo mantiene:* las plataformas van en `.github/FUNDING.yml` (el botón Sponsor) y la página en la variable del repositorio `NESTALIS_DONATE_URL` (la entrada del menú del programa, en las compilaciones del flujo de versiones); sin ella el programa no muestra esa entrada.

## Tests

`tests/test_robustness.cpp` da a los lectores ficheros estropeados: los ejemplos del programa cortados en decenas de sitios, con bytes cambiados al azar, con líneas perdidas, y basura pura; y al anidado y al plan de corte, piezas sin sentido (sin área, que se cruzan consigo mismas, sin contorno, con agujeros fuera, más grandes que la chapa, con cantidad cero). Solo pide que nada se cuelgue ni se cierre y que lo que salga tenga sentido. Encontró un fallo real: un SVG dañado podía dejar el programa colgado para siempre (un número sin cifras contaba como número y el lector no avanzaba); ya está corregido. La comprobación de la interfaz hace lo mismo con proyectos, SVG y listas CSV dañados: un proyecto con la colocación estropeada se abre igual con su lista de piezas, y los valores absurdos (tamaños negativos, cantidades de millones) se acotan.

**Comprobación de la aplicación** (`tests/gui/check.cpp`, con `-DNESTALIS_GUI_CHECKS=ON`): maneja el programa entero desde el código y guarda una captura de cada paso. Se explica en `CONTRIBUTING.md`.

`tests/test_cut_plan.cpp` comprueba el plan de corte: el orden (lo de dentro primero, por columnas, repartiendo el calor), las entradas, el ancho de corte, las microuniones, el grabado, la línea de retal y el corte en línea común.

`tests/test_postprocessor.cpp` comprueba los postprocesadores: el genérico ISO escribe exactamente el mismo programa que antes, un polígono de muchos lados se convierte en arcos G2/G3 de la circunferencia, y los detalles de cada dialecto (números de línea de Fanuc, M07 y G41 de Hypertherm, comentarios con `;` de GRBL, HP-GL…).

La comprobación de la interfaz prueba el DNC con un pseudoterminal que hace de control: pide el programa con XON, lo frena con XOFF a mitad, lo deja seguir, y lo recibido es exactamente el programa con «%», CR LF y sin acentos. También abre los cuatro ejemplos.

`tests/test_nesting_solver.cpp` comprueba también los giros por pieza: una pieza larga con laminado no se cruza aunque solo cabría cruzada, en un anidado con muchas copias ninguna sale girada de más, y una regla imposible (solo 45° con giros de 90°) la deja a 0°.

`tests/test_postprocessor.cpp` también comprueba el DXF por chapa: una polilínea por contorno en su capa, sin entradas, las microuniones dibujadas enteras, el origen abajo a la izquierda, y que el visor lo vuelve a leer.

`tests/test_program_reader.cpp` comprueba el lector de programas: el programa de cada uno de los nueve postprocesadores, leído otra vez, da los mismos metros de corte y de grabado, las mismas perforaciones y chapas que el plan, y el genérico, el mismo tiempo; además, los arcos con I J y con R, pulgadas, coordenadas relativas, las esperas de Fanuc y Sinumerik, los códigos de antorcha y de marcador, las microuniones, los cambios de chapa, los avisos con su línea y el HP-GL.

`tests/test_outline.cpp` comprueba cómo se convierten contornos sueltos en piezas (texto e imágenes): huecos e islas, reglas de relleno, motas, piezas repetidas y el suavizado de los escalones de píxel.

`tests/test_nfp_oracle.cpp` y `tests/test_nesting_solver.cpp` no comprueban que "sale algo", sino la propiedad que importa: para miles de posiciones, lo que dice el NFP coincide con la colisión real calculada con operaciones booleanas exactas; y en cada solución ninguna pieza solapa con otra ni se sale de la chapa, respetando separación y margen.
