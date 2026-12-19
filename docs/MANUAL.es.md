# Manual de Nestalis

Nestalis coloca piezas en chapas para cortarlas con el menor desperdicio, y prepara todo lo que necesita el taller: el programa de la máquina, el presupuesto y los papeles. Este manual cuenta lo necesario para trabajar con él, paso a paso. Se abre con **F1** o con el botón **?** a la derecha de las pestañas.

## Primeros pasos
<!-- id: start -->

Un trabajo tiene siempre los mismos cuatro pasos. Son los cuatro bloques numerados de la ventana:

1. **Piezas.** Añade lo que quieres cortar: **Abrir…** (archivos SVG o DXF, o arrástralos a la ventana), **Biblioteca** (bridas, escuadras, engranajes… a medida) o **Dibujar**. Ajusta la cantidad de cada pieza en la lista.
2. **Chapa.** Elige el **formato** (o escribe la medida), el **borde** que se deja libre, la **separación** entre piezas y el **material** con su **espesor**.
3. **Colocación.** Pulsa **Anidar** (F5). Nestalis coloca las piezas en las chapas que hagan falta. Si quieres colocarlas tú, cambia a **Manual**.
4. **Corte.** Elige la **máquina**, mira la **ruta** y pulsa **Simular** para ver cómo cortará. Después **Enviar** (o Exportar › G-code) le da el programa a la máquina.

**Para probar sin preparar nada:** abre un ejemplo de *Documentos › Nestalis › Ejemplos*. `02 Complete nested job.nestalis` es un trabajo ya anidado: ábrelo, pulsa Simular y mira el resultado.

Abajo de la vista, la **barra de resultados** da en todo momento las piezas, las chapas, el aprovechamiento (densidad), el tiempo, el coste, las entradas y la hora a la que terminaría.

## La ventana
<!-- id: window -->

- **Pestañas de arriba (ribbon).** Siguen los pasos del trabajo:
  - **Inicio:** abrir, guardar, exportar, y el trabajo entero en una fila (Biblioteca, Dibujar, Anidar, Simular, Postprocesadores, Enviar). Con esta pestaña basta para el día a día.
  - **Piezas**, **Colocación**, **Corte** y **Documentos:** todo lo demás, por temas.
- **Arriba a la derecha:** buscar una función (lupa, **Ctrl+K**), atajos de teclado, idioma, tema claro u oscuro y esta ayuda (**?**).
- **Izquierda:** la lista de piezas. El botón derecho sobre una pieza abre todo lo que se puede hacer con ella.
- **Centro:** las chapas. Rueda del ratón para acercar, arrastrar el fondo para mover, doble clic (o **F**) para verlas enteras.
- **Derecha:** los bloques Chapa, Colocación y Corte. La flecha junto al título de cada bloque lo pliega.
- **Ayuda en cada ventana.** Cada ventana abre este manual en su propio tema de tres formas, todas iguales: el botón **Ayuda** de abajo, la tecla **F1** y, en Windows, el **?** de la barra de título. En la ventana principal, **F1** o el **?** de arriba a la derecha.

**¿No encuentras algo?** Pulsa **Ctrl+K** y escribe lo que buscas («hoja de taller», «girar», «retal»…): sale la función, con su atajo, y se ejecuta con Intro. Todas las funciones están también en los menús.

## Piezas
<!-- id: parts -->

- **Abrir…** (Ctrl+O) importa **SVG** o **DXF**. Cada contorno cerrado es una pieza y los interiores son agujeros. En un DXF, un texto dentro de la pieza le da nombre, y «soporte x4» pide 4 unidades.
- **Biblioteca** (Ctrl+B): 40 formas típicas a medida (placas, bridas, arandelas, engranajes, piñones, escuadras, rótulos…). Escribe las medidas, mira la vista previa y añádela. Con el botón derecho en una pieza de la lista, **Guardar en mi biblioteca** la deja para otros trabajos.
- **Dibujar** abre el editor de piezas: rectángulos, círculos, polígonos, arcos, agujeros, chaflanes y redondeos, con cotas.
- **Texto a piezas**, **Imagen a pieza** (calca un logo o un dibujo) y **Pieza plegada** (un perfil o una bandeja a partir de sus cotas, con su desarrollo exacto) están en la pestaña Piezas.
- **La vista 3D** (en el editor de piezas, **Ver en 3D**, y en la pieza plegada): arrastra para girarla y la rueda acerca. Los botones de su esquina superior derecha la **ajustan a la vista**, la muestran **a toda la ventana** (oculto el dibujo o el desarrollo; el mismo botón lo devuelve) y, en el editor, la **cierran** (el dibujo solo). Teclas: **F** para ajustar la vista, **1 2 3 4** para las vistas, flechas para girarla.
- **Cotas.** El botón **Cotas** (o **D**) las muestra u oculta, y cada vista lo recuerda: en el dibujo, el ancho y el alto de la pieza y el diámetro de los agujeros redondos; en 3D, el largo, el ancho y el alto que se ven desde esa vista (en planta, largo y ancho; en alzado, largo y alto; en iso, los tres); en el desarrollo de una pieza plegada, dónde va cada línea de plegado, de borde a borde, y el largo.
- **Lista de materiales (CSV)** del ERP o del CAD: menú **⋯** del bloque Piezas › *Importar lista de piezas (CSV)…*
- **Revisar las piezas** (F8) busca lo que puede no salir bien con ese espesor y esa máquina: zonas más finas que el haz, agujeros demasiado pequeños, piezas que no caben…
- **Botón derecho sobre una pieza:** detalles y cuántas caben, giros permitidos (por ejemplo, solo 0° y 180° para respetar el laminado), pieza urgente (va en las primeras chapas), pieza de relleno (solo en el hueco libre), simétrica…

## Chapa y material
<!-- id: sheet -->

- **Formato:** chapas de 2000 × 1000 a 6000 × 2000, tableros de 2440 × 1220, planchas de láser de mesa… o escribe la medida.
- **Borde:** lo que se deja libre alrededor de la chapa. **Separación:** la distancia entre piezas.
- **Material y espesor:** los usan el presupuesto, la hoja de taller, los nombres de los programas y la **tabla de corte** de la máquina. Debajo se ve lo que la tabla da para ellos.
- **Almacén** (Ctrl+Mayús+A): las chapas y los retales que hay en el taller. **Usar en este trabajo** pone su medida, material y espesor. **Guardar el retal de este trabajo** apunta lo que sobra.
- **Comparar formatos:** anida el trabajo en cada formato y en lo que hay en el almacén, y dice cuál sale más barato.
- **Zonas libres:** zonas donde no puede ir ninguna pieza (las garras, una zona dañada).

## Colocación
<!-- id: nesting -->

- **Automática:** elige los **giros** permitidos y el tiempo de **optimización** y pulsa **Anidar** (F5). Más tiempo suele dar menos chapas. Mientras calcula, el botón pasa a ser **Detener**.
- **Manual** (Ctrl+2): arrastra piezas de la lista a la chapa, muévelas con el ratón o las flechas (1 mm; con Mayús 10 mm; con Ctrl 0,1 mm), **R** las gira y **Supr** las quita. Con la colisión activada nunca se solapan.
- **Rellenar** llena el hueco libre con copias de la pieza elegida. **Desanidar** vacía las chapas sin tocar la lista.
- **Deshacer** (Ctrl+Z) deshace también un anidado entero, así que puedes probar sin miedo.
- **Vista:** nombres de las piezas (Ctrl+L), cotas, mapa de calor y regla para medir (**M**).

## Corte y simulación
<!-- id: cutting -->

- **Máquina…:** el tipo de máquina (láser de fibra o CO₂, plasma, oxicorte, chorro de agua, router, cuchilla), sus velocidades, perforación, entrada, sangría, microuniones y precio por hora. Hay trece máquinas típicas para empezar, y las tuyas se guardan como **máquinas del taller**.
- **Orden de corte:** el más corto, por filas, de dentro afuera… Los agujeros siempre van antes que el contorno que los rodea.
- **Opciones de corte**, con los botones del bloque Corte: **Ruta** (ver el recorrido), **Línea de retal**, **Números** (grabar el número de cada pieza), **Plegado** (marcar las líneas de plegado), **Línea común** (un solo corte entre dos piezas que se tocan), **Esqueleto** (trocear el esqueleto) y **Escudo** (el cabezal evita las piezas que pueden volcar).
- **Simular** (Espacio para pausar): la máquina cortando, con el reloj y la velocidad. Sirve para ver el orden y descubrir problemas antes de cortar.
- **Comparar máquinas:** el mismo trabajo en cada máquina del taller, con su tiempo y su coste.

## Tablas de corte
<!-- id: cuttables -->

Una tabla de corte dice a qué **velocidad**, con qué **perforación**, **sangría**, **entrada**, **potencia** y **gas** corta la máquina cada material en cada espesor.

- **Corte › Tablas de corte…** Elige una tabla y pulsa **Usar en esta máquina**. Desde ese momento, al cambiar el material o el espesor de la chapa, la máquina toma sola sus ajustes.
- **Entre dos espesores**, se calculan. Si la chapa es **más gruesa** que lo que cubre la tabla, se usan los ajustes propios de la máquina y la tarjeta Chapa lo avisa en naranja.
- **Tablas incluidas:** fibra 3 kW, CO₂ 100 W, plasma 65 A, oxicorte y chorro de agua. Son **cifras orientativas**: pulsa **Duplicar** y pon las del manual de tu máquina.
- **Importar CSV** trae una tabla de una hoja de cálculo. Necesita las columnas material, espesor y velocidad; el resto es opcional. Valen el punto y coma y los decimales con coma.
- **Probar con:** escribe un material y un espesor y verás qué daría la tabla.

## Postprocesadores
<!-- id: posts -->

El postprocesador escribe el programa como lo entiende el control de **tu** máquina (Fanuc, Fagor, Sinumerik, Hypertherm, GRBL, ESSI…).

- **Corte › Postprocesadores:** a la izquierda, la lista; en el centro, los ajustes; a la derecha, **el programa que escribe** con este trabajo, entero. Usa **Buscar**, **Copiar** y **Ampliar** para leerlo cómodamente.
- **Usar en esta máquina** lo deja como el de la máquina actual.
- **¿No está tu máquina?** Tienes tres formas de conseguirla:
  - **Encontrar mi máquina:** por fabricante y modelo.
  - **Aprender de un programa:** abre un programa que tu máquina ya corta bien, y Nestalis copia su forma.
  - **Leer un manual:** abre el manual de programación del control (ver [Leer un manual con IA](help:ai)).
- **La comprobación:** cada programa se vuelve a leer y se compara con el plan de corte. Si algo no cuadra (un código que falta, un movimiento distinto), se dice antes de cortar.
- **Visor de programas** (Ctrl+Mayús+V): abre cualquier programa CNC y lo dibuja sobre la chapa, línea a línea.

## Leer un manual con IA
<!-- id: ai -->

**Postprocesadores › Leer un manual…** abre el manual de programación del control (PDF o texto) y busca cómo quiere la máquina sus programas: comentarios, pausas, códigos de encendido y apagado, marcador, fin de programa…

- **Cada hallazgo** sale con su **página** y las **palabras del manual**, y la página se ve al lado con esas palabras marcadas. Marca lo que esté bien, elige de qué postprocesador partir y pulsa **Crear el postprocesador**.
- **Con un modelo de IA** se encuentra mucho más. En **Modelos de IA…** puedes:
  - **descargar** uno de la lista (cada uno con su explicación, lo que ocupa y la memoria que pide; Qwen3.5 4B es el recomendado);
  - **añadir un archivo .gguf** que ya tengas;
  - **conectarte a un servidor** (Ollama, LM Studio).
- **Privacidad:** el modelo funciona en tu ordenador. El manual no sale de él y, una vez descargado el modelo, no hace falta Internet.
- **La IA no puede inventar:** una respuesta solo cuenta si sus palabras están en el manual.
- **Revisa siempre** la página de cada hallazgo y prueba el primer programa en un retal.

## Enviar a la máquina
<!-- id: send -->

- **Enviar** guarda el programa (o un programa por chapa) en la **carpeta de la máquina** (la de red, o un USB), con un nombre que dice el trabajo, el material y el espesor. La carpeta se elige en la ventana de la máquina.
- **Exportar › G-code** guarda el programa donde tú quieras.
- **Conectar** controla en directo una máquina GRBL por USB o por red: enviar, pausar, seguir y ver por dónde va.
- **Datos del trabajo** (cliente, orden de trabajo, notas) van en el programa, en la hoja de taller y en el registro.

## Documentos
<!-- id: documents -->

En la pestaña **Documentos**:

- **Presupuesto:** material, corte, plegado y margen, por pieza y en total, en PDF.
- **Hoja de taller:** para el operario. Lleva las chapas dibujadas, el orden, la máquina con sus ajustes (y el gas de la tabla de corte) y las notas.
- **Etiquetas** de las piezas, **planos** de cada pieza, **hoja de plegado** y **lista de piezas (CSV)**.
- **Registro de trabajos:** cada trabajo enviado, con su tiempo y su material, para saber qué se ha cortado.

## En el navegador
<!-- id: web -->

Nestalis funciona también en el navegador: la misma ventana, sin instalar nada, y todo se calcula en tu ordenador (los dibujos no se envían a ninguna parte). Tras la primera visita abre al momento, también sin internet.

- **Instálalo como aplicación** (Chrome, Edge): *Ayuda › Instalar Nestalis como aplicación*. Tendrá su propia ventana e icono, y abrirá los archivos `.nestalis`, `.dxf` y `.svg` con doble clic.
- **Archivos.** En Chrome y Edge, Abrir y Guardar usan las ventanas de tu ordenador, y *Guardar* escribe en el mismo archivo que abriste: como en el escritorio, también al día siguiente (el navegador pide permiso una vez). En Firefox y Safari los archivos se eligen con el selector del navegador y lo que se guarda va a las descargas. También puedes arrastrar archivos a la ventana. *Abrir reciente* sigue funcionando: el navegador guarda una copia de lo que abriste y guardaste.
- **Enviar a la máquina.** En Chrome y Edge, elige una vez la carpeta de la máquina (su USB o su carpeta compartida) y los programas se escriben allí. En Firefox y Safari se descargan, para llevarlos a la máquina. Un navegador no puede llegar a un cable ni a la red, así que la conexión ofrece solo la máquina virtual.
- **Tus ajustes, piezas propias, almacén y registro de trabajos** los guarda el navegador. Usa una sola pestaña: si abres otra, avisa, porque las dos se pisarían.
- **Velocidad.** El anidado usa todos los núcleos del procesador cuando la página lo permite (lo dice mientras carga); si no, uno.
- El modelo de IA local no está disponible en el navegador (pesa varios GB); sí se puede usar un servidor de IA.

## Atajos de teclado
<!-- id: shortcuts -->

Los más útiles:

| Atajo | Qué hace |
|---|---|
| Ctrl+K | Buscar cualquier función |
| F1 | Esta ayuda |
| Ctrl+O · Ctrl+S | Abrir · Guardar |
| F5 | Anidar |
| Ctrl+1 · Ctrl+2 | Colocación automática · manual |
| R · Supr | Girar · quitar la pieza seleccionada |
| Ctrl+Z · Ctrl+Y | Deshacer · Rehacer |
| F · doble clic | Ver las chapas enteras |
| M | Medir |
| F8 | Revisar las piezas |
| Ctrl+B | Biblioteca de piezas |

[Ver todos los atajos](help:action-shortcuts)

## Problemas frecuentes
<!-- id: faq -->

**Una pieza sale en rojo.** Pisa otra pieza o se sale de la chapa (en modo manual con la colisión desactivada), o no cabe en ningún giro. Muévela, o vuelve a anidar.

**Un DXF sale sin piezas o con piezas rotas.** Los contornos tienen que estar cerrados. Nestalis une los trozos que casi se tocan, pero no los que están lejos. Revisa el dibujo en el CAD, o ábrelo con **Dibujar** para ver qué ha leído.

**Anidar deja mucho hueco.** Permite más giros (cada 90° o cada 45°), sube el tiempo de **Optimizar**, o usa **Rellenar** con una pieza pequeña para aprovechar el retal.

**La máquina no entiende el programa.** Comprueba en **Postprocesadores** que el elegido es el de tu control. Si no está, prueba *Encontrar mi máquina*, *Aprender de un programa* o *Leer un manual*.

**El tiempo no se parece al real.** Ajusta en **Máquina…** la velocidad, la perforación y el cambio de chapa, o usa una **tabla de corte** con los datos de tu máquina.

**Algo no funciona como debería.** En **Ayuda › Informar de un problema…** se prepara un informe con los detalles del programa para enviarlo al proyecto.
