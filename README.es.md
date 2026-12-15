<p align="center"><img src="assets/icon.svg" width="128" alt="Citadel"></p>

<h1 align="center">Citadel para Linux</h1>
<p align="center"><b>Chat con modelos de lenguaje locales servidos por Ollama.</b></p>

<p align="center"><a href="README.md">English</a> · <b>Español</b> · <a href="README.ja.md">日本語</a></p>

<p align="center"><img src="docs/images/chat_dark_es.png" width="560" alt="Una conversación en Citadel, tema oscuro"></p>

Gabriel Castiglia · 13 de diciembre de 2026 · versión 1.4.3 · GPL-2.0-only

> **Hecho para Linux de 64 bits con GTK 4.14 o posterior**: Debian 13, Ubuntu 24.04, Linux Mint 22 o más nuevos, con
> cualquier escritorio, en Wayland y en X11. Probado en Linux Mint 22.3 con Cinnamon (X11) y en Weston (Wayland).
> [Ollama](https://ollama.com) ejecuta los modelos.

Citadel es una ventana de chat para los modelos de lenguaje que [Ollama](https://ollama.com) ejecuta en la misma
computadora. Nada de lo que escribes sale de ella: la app solo habla con Ollama en `127.0.0.1:11434`, salvo que elijas
usar Ollama en otra computadora tuya por SSH (ver [Ollama en otra computadora](#ollama-en-otra-computadora)); la única
otra conexión es la búsqueda diaria de una versión nueva en GitHub (ver [Actualizaciones](#actualizaciones)), que no
envía nada tuyo. Versión para Windows: <https://github.com/Gabriel-Castiglia/citadel-windows> · versión para macOS:
<https://github.com/Gabriel-Castiglia/citadel>. Las mismas funciones; las conversaciones son los mismos archivos en las
tres.

Citadel es una ventana de chat, no un agente. El modelo no puede abrir archivos, ejecutar comandos ni navegar por la
web. Recibe lo que escribes, los archivos de texto que adjuntas, unas reglas que van con cada consulta y, cuando lo
pides, una de tus memorias guardadas.

- Las respuestas aparecen a medida que se escriben, en Markdown, con bloques de código que tienen su propio botón
  Copiar.
- **Razonar** hace que el modelo piense antes de responder: más lento, mucho más preciso en cuentas, conteos, lógica y
  fechas.
- **Memorias:** `/save` pide al modelo un borrador de memoria de la conversación, que revisas antes de que la app lo
  escriba; `/mem <tema>` carga una en la conversación.
- Búsqueda en todas las conversaciones, exportación a Markdown, archivos de texto adjuntos.
- Inglés, español y japonés; tema claro, oscuro o como el sistema, y doce colores.

## Requisitos e instalación

1. **Ollama**, con su instalador oficial (deja Ollama funcionando como servicio del sistema, que arranca con la
   computadora):

   ```sh
   curl -fsSL https://ollama.com/install.sh | sh
   ```

   Después descarga un modelo:

   ```sh
   ollama pull qwen3:8b
   ```

   Citadel empieza con el modelo `qwen3-8b-32k:latest` elegido cuando está instalado, y si no, con el primero que lista
   Ollama. Ese nombre es Qwen3 8B con un contexto de 32.768 tokens, creado así:

   ```sh
   printf 'FROM qwen3:8b\nPARAMETER num_ctx 32768\n' > Modelfile
   ollama create qwen3-8b-32k -f Modelfile
   ```

   Qwen3 8B necesita unos 7 GB de memoria mientras está cargado. Sin una tarjeta gráfica que Ollama admita, el modelo
   corre en el procesador y responde mucho más lento; en una computadora chica, prueba un modelo chico como
   `qwen3:1.7b`.

2. **Citadel:** `citadel_<versión>_amd64.deb` desde
   [Releases](https://github.com/Gabriel-Castiglia/citadel-linux/releases/latest). Ábrelo con el instalador de
   software de tu escritorio, o:

   ```sh
   sudo apt install ./citadel_1.4.3_amd64.deb
   ```

   Citadel aparece en el menú de aplicaciones (Accesorios) y como el comando `citadel`. Arranca en el idioma del
   escritorio cuando es español o japonés, y en inglés si no.

Para desinstalar: `sudo apt remove citadel`. Tus conversaciones, memorias y ajustes quedan en tu carpeta personal (ver
[Archivos](#archivos)), así una instalación posterior los encuentra; borra esas carpetas para quitarlos también.

### Actualizaciones

Citadel busca una versión nueva una vez por día, unos segundos después de abrirse, y Acerca de → Buscar
actualizaciones busca en el momento. Cuando hay una, hace una sola pregunta: Actualizar ahora, Ver novedades (abre la
página de la versión) o Más tarde. Actualizar ahora hace el resto solo: descarga el paquete con su firma
(`citadel_<versión>_<arq>.deb.sig`, hecha con una de las dos claves del autor); un paquete sin firma válida se borra y
nunca se instala. Si hay una respuesta en curso, Citadel pregunta antes si esperarla o detenerla, así queda guardada en
su conversación. La instalación pide la contraseña de administrador (`pkexec`); lo que corre entonces como administrador
copia el paquete a una carpeta que solo el administrador puede escribir, vuelve a comprobar en esa copia la firma, y que
sea Citadel de la versión ofrecida, e instala la copia, así no se instala ni un paquete cambiado mientras tanto ni uno
más viejo, aunque también esté firmado. Después Citadel se cierra, se abre la versión nueva y vuelven el texto que
estabas escribiendo, sus adjuntos
y la conversación abierta. Un aviso arriba de la ventana dice «Citadel se actualizó a la versión …». Si no se da la
contraseña o la instalación falla, un mensaje dice «Citadel … no se instaló; sigue la versión …» y Citadel sigue como
estaba. Una versión que no trae paquete para esta computadora ofrece en cambio Abrir la página o Más tarde, para
descargarla a mano.

<p align="center"><img src="docs/images/update_es.png" width="380" alt="La pregunta por una versión nueva"></p>

## Uso

<p align="center"><img src="docs/images/welcome_es.png" width="480" alt="La pantalla de bienvenida"></p>

Escribe en el cuadro de abajo y pulsa Enter para enviar. Shift+Enter (o Alt+Enter) empieza una línea nueva. La
respuesta aparece a medida que se escribe, en Markdown: títulos, listas, tablas, citas, negrita, código en línea,
enlaces y bloques de código en un recuadro monoespaciado con su propio botón Copiar. Un enlace se abre en el navegador,
y al pasar el puntero muestra su dirección. El texto de una respuesta se puede seleccionar con el ratón. Debajo de cada
respuesta están el botón Copiar de la respuesta entera, el modelo, su velocidad en tokens por segundo, los segundos que
tardó y, si Razonar estaba activo, «razonado».

Citadel abre una sola ventana: abrirlo otra vez (desde el menú, por ejemplo) trae al frente la ventana abierta. La
ventana se abre con el tamaño que tenía al cerrarse, maximizada si lo estaba.

### Conversaciones

La barra lateral lista las conversaciones, la más nueva primero. Ctrl+N o el botón del lápiz empieza una nueva, y su
título es la primera línea del primer mensaje. Con clic derecho en una conversación: Renombrar…, Exportar a Markdown… y
Eliminar…; eliminar pregunta antes y borra su archivo del disco, y no se puede deshacer.

### Buscar

El campo de búsqueda (Ctrl+F) busca en todas las conversaciones guardadas, sin distinguir mayúsculas, tildes ni saltos
de línea. Primero van las conversaciones cuyo título coincide; debajo, en «En los mensajes», cada mensaje que contiene el
texto (lo que escribiste o una respuesta) aparece con su conversación, su fecha y las palabras alrededor, resaltadas. Un
clic en un resultado abre esa conversación en ese mensaje.

<p align="center"><img src="docs/images/search_es.png" width="480" alt="Resultados de búsqueda en los mensajes"></p>

### Exportar a Markdown

El botón de exportar del encabezado, junto al idioma, guarda la conversación que se ve como archivo `.md`; con clic
derecho en una conversación de la barra lateral se exporta esa. El archivo tiene el título, la fecha, el modelo y cada
turno bajo un título «Usuario» o «Asistente»; las respuestas conservan su Markdown y sus bloques de código, y los
adjuntos y el razonamiento van en bloques plegados. Con «Abrir después de exportar» marcado en el mismo menú, el archivo
se abre con la app que tu escritorio usa para los `.md`.

### Modelos

La lista de modelos, arriba a la derecha, muestra todos los modelos instalados en Ollama y los vuelve a leer cada vez
que se abre; elige uno y el próximo mensaje va a ese. La elección se recuerda, y cada respuesta muestra debajo el modelo
que la escribió, así una conversación puede comparar varios. Para agregar un modelo, instálalo desde una terminal y abre
la lista otra vez:

```sh
ollama pull gemma3:12b
```

Sirve cualquier modelo de chat de la [biblioteca de Ollama](https://ollama.com/library). Los modelos que no pueden
razonar (Ollama no lista «thinking» entre sus capacidades) aparecen con «(sin Razonar)», y con uno de ellos elegido el
botón Razonar se atenúa y su ayuda dice por qué.

Ollama da a cada modelo una ventana de contexto de unos pocos miles de tokens, salvo que el modelo diga otra cosa. Para
conversaciones largas o adjuntos grandes, crea una variante con una ventana mayor, como en
[Requisitos e instalación](#requisitos-e-instalación), y elígela en la lista.

### Estado

La línea bajo el cuadro de texto dice si Ollama responde y dónde (en esta computadora o en otra por SSH), si el modelo
está cargado o se cargará con el próximo mensaje, qué está haciendo el modelo (cargando, razonando, escribiendo) con los
segundos transcurridos, y la velocidad de la última respuesta. Cuando Ollama no responde, la misma línea dice cómo
iniciarlo, o muestra el error de SSH.

### Razonar

El botón Razonar hace que el modelo piense antes de responder; se rellena con el color de acento mientras está activo.
El razonamiento va en un bloque atenuado sobre la respuesta, plegado, mostrando la última línea mientras el modelo
piensa, y se abre con un clic. Razonar es más lento y mucho más preciso en cuentas, conteo de letras o palabras, lógica y
fechas. Sin él, el modelo responde enseguida y sirve para explicaciones, redacción, traducción y código. Con Razonar, una
respuesta puede escribir hasta 8000 tokens; sin él, hasta 3000.

### Detener

Mientras se escribe una respuesta, el botón de enviar se convierte en Detener (también Esc). Cierra la conexión y Ollama
deja de generar; lo escrito hasta ahí queda, marcado «Detenido». Esc también cancela una memoria que `/save` todavía
está redactando.

### Adjuntos

Arrastra un archivo `.txt` o `.md` al cuadro de texto para adjuntar su texto al próximo mensaje; una ficha muestra el
nombre y su largo en caracteres, con un botón para quitarlo. Se pueden adjuntar varios archivos a un mensaje. Otros tipos
de archivo se rechazan con «Solo se pueden adjuntar archivos .txt o .md.», y un archivo de más de 2 MB también. El texto
se lee en la codificación en que se guardó: la que nombra su marca de orden de bytes, si no UTF-8, si no la del
escritorio, Shift_JIS en un escritorio japonés, o Windows-1252, así un archivo viejo de Windows no muestra caracteres
rotos.

### Memorias

Una memoria es un archivo Markdown corto en la carpeta de memorias, listado en el `_index.md` de esa carpeta con una
línea por memoria:

```
`viaje-kioto.md` — Viaje a Kioto en marzo: fechas y reservas
```

El índice va con cada consulta, así el modelo sabe qué memorias existen. Su contenido no, hasta que cargas una:

- `/mem <tema>` busca la memoria cuya línea del índice o cuyo nombre de archivo comparte más palabras con el tema (sin
  distinguir tildes ni mayúsculas) y la agrega a la conversación. Una ficha muestra «memoria cargada:» y el archivo.
- `/save` pide al modelo que escriba una memoria de la conversación actual: un título, la línea
  `_Updated: AAAA-MM-DD | Model: <modelo>_` y los datos que vale la pena guardar, en el idioma de la conversación. Se
  abre una vista previa donde se pueden editar el nombre del archivo, la línea del índice y el texto. Si el archivo ya
  existe, la vista previa avisa que se reemplazará. Guardar escribe el archivo y su línea del índice, los vuelve a leer
  del disco y recién entonces lo confirma en la conversación.

<p align="center"><img src="docs/images/save_es.png" width="460" alt="La vista previa de la memoria tras /save"></p>

Citadel escribe las memorias, no el modelo. Los modelos locales chicos suelen contestar «guardado» sin guardar nada, así
que el modelo solo redacta el texto y la app lo escribe y lo comprueba.

## Ajustes

El botón Ajustes al pie de la barra lateral (o Ctrl+,) abre una ventana con cuatro pestañas.

<p align="center"><img src="docs/images/settings_es.png" width="460" alt="Ajustes, pestaña Memorias"></p>

| Pestaña | Qué contiene |
|---|---|
| Memorias | La carpeta de memorias (Elegir…, o Por defecto para volver a `~/.local/share/citadel/memories`), la lista de memorias con sus líneas del índice, Actualizar (vuelve a leer la carpeta), Abrir carpeta, Mostrar en el gestor de archivos para cada memoria, y Eliminar, que pregunta antes y borra el archivo y su línea del índice. |
| Reglas | Las reglas que van al principio de cada consulta, editables. Guardar (Ctrl+S) las escribe; Descartar cambios los descarta; Restaurar las originales vuelve a las reglas de fábrica. |
| Ollama | Dónde corre Ollama: en esta computadora (127.0.0.1:11434) o en otra por SSH. Aplicar y probar conecta en el momento y lista los modelos encontrados. |
| Apariencia | El idioma de la interfaz, Como el sistema, Claro u Oscuro, y el color de los botones y del ícono. |

Cambiar el idioma o el tema con Ajustes abierto redibuja la ventana sin perder las reglas que se están editando y aún no
se guardaron, ni un destino SSH aún no aplicado. Cualquier carpeta puede ser la de memorias, incluso una que use otra
herramienta, siempre que mantenga el mismo formato de `_index.md`.

### Reglas

Cada consulta empieza con un mensaje de sistema hecho del archivo de reglas, el índice de memorias y las memorias
cargadas con `/mem`. El archivo de reglas es `~/.config/citadel/rules.md`, creado en el primer arranque con estas reglas:

1. Responder en el idioma del usuario y exactamente lo que se pidió; si solo se pide el resultado, dar solo el resultado.
2. No inventar: si la respuesta no se sabe, es posterior a los datos de entrenamiento, es privada o trata de algo que
   puede no existir, decirlo en una oración.
3. Comprobar la premisa y decir primero si es falsa.
4. Formatos exactos: solo JSON, solo una lista o exactamente N elementos significa exactamente eso.
5. Código: un bloque Markdown con la función completa, sin `input()` ni llamadas de ejemplo.
6. Traducción: dejar sin cambios el texto entre comillas invertidas, rutas, comandos, números y nombres, y responder solo
   con la traducción.
7. El modelo corre localmente con Ollama y nada sale de la computadora.

La última regla existe porque un modelo local al que se le pregunta dónde corre suele contestar que en la nube, cosa que
no puede saber.

### Idioma, tema y color

La interfaz está en inglés, español y japonés. El botón de idioma arriba a la derecha, junto a la lista de modelos, abre
el menú de idiomas, y Ajustes → Apariencia tiene la misma elección bajo «Idioma / Language / 言語»; el cambio se aplica
en el momento a todas las ventanas abiertas y se recuerda. El idioma de la interfaz no cambia el de las respuestas: el
modelo responde en el idioma en que escribes.

Ajustes → Apariencia también elige el aspecto: como el sistema (claro u oscuro, como tus otras apps, y lo sigue mientras
Citadel está abierto), claro u oscuro, que es el predeterminado. Debajo, doce colores cambian los botones, la selección
y el ícono dentro de las ventanas de Citadel; el verde es el original. El menú de aplicaciones y la barra de tareas
conservan el ícono verde.

<p align="center"><img src="docs/images/appearance_es.png" width="460" alt="Ajustes, pestaña Apariencia"></p>

## Acerca de

El botón ⓘ al pie de la barra lateral, junto a Ajustes, abre Acerca de Citadel: la versión, el autor, la licencia y las
direcciones de los repositorios, que se abren en el navegador. Ver licencia abre el texto de la GPL versión 2 que guarda
el sistema, Buscar actualizaciones busca una versión nueva en el momento, y Cerrar cierra la ventana.

<p align="center"><img src="docs/images/about_es.png" width="340" alt="Acerca de Citadel"></p>

## Privacidad

- Las conversaciones, reglas, memorias y ajustes son archivos comunes en tu carpeta personal (ver
  [Archivos](#archivos)); nada se envía a un servicio en la nube, y Citadel no tiene cuentas, analíticas ni telemetría.
- Las consultas van solo a Ollama: en esta computadora, o en otra tuya por un túnel SSH.
- La búsqueda diaria de actualizaciones pregunta a GitHub por la última versión de Citadel; envía la versión de Citadel y
  nada más. Una actualización se instala solo si su paquete trae la firma del autor.
- El modelo solo ve lo que escribes, los archivos que adjuntas, las reglas, el índice de memorias y las memorias que
  cargas con `/mem`. No puede leer archivos, ejecutar comandos ni navegar por la web.

## Ollama en otra computadora

Un modelo demasiado grande para esta computadora puede correr en otra tuya, y Citadel puede usarlo por SSH. Citadel
inicia el comando `ssh` del sistema con un túnel desde un puerto local libre hasta el puerto 11434 de esa computadora,
manda cada consulta por él y lo cierra al salir (el sistema lo termina aunque Citadel se cierre de golpe). El puerto de
Ollama nunca se abre a la red: la otra computadora solo tiene que aceptar SSH.

En la computadora que ejecuta el modelo:

1. Instala Ollama y los modelos, como en [Requisitos e instalación](#requisitos-e-instalación). Ollama solo necesita
   escuchar en `127.0.0.1`, lo que hace por defecto.
2. Activa el servidor SSH: en Linux, `sudo apt install openssh-server`; en una Mac, Ajustes del Sistema → General →
   Compartir → Sesión remota.
3. Autoriza la clave pública de esta computadora (`~/.ssh/id_ed25519.pub`; créala con `ssh-keygen -t ed25519` si no
   existe). En el `~/.ssh/authorized_keys` del usuario de la otra computadora, una línea como esta deja que esa clave
   reenvíe el puerto de Ollama y nada más (sin shell, sin comandos, sin otros puertos):

   ```
   restrict,port-forwarding,permitopen="127.0.0.1:11434",command="/usr/bin/false" ssh-ed25519 AAAA… nombre
   ```

En esta computadora, abre Ajustes → Ollama, elige «En otra computadora, por SSH», escribe el destino (`usuario@equipo`,
o un nombre `Host` de `~/.ssh/config`) y haz clic en Aplicar y probar. La línea de resultado lista los modelos
encontrados, y la línea de estado bajo el cuadro de texto dice «Ollama en <equipo> (SSH)». Citadel nunca pide
contraseña (ejecuta ssh en modo por lotes), así que la clave tiene que funcionar sin ella, o estar cargada en el agente
SSH. La primera conexión a un equipo nuevo guarda su clave en `known_hosts`; si esa clave cambia después, la conexión
falla, como en cualquier cliente SSH. Si la conexión se corta, Citadel la abre de nuevo con la próxima consulta.

## Teclado

| Teclas | Acción |
|---|---|
| Enter | Enviar |
| Shift+Enter, Alt+Enter | Línea nueva |
| Ctrl+N | Conversación nueva |
| Ctrl+F | Buscar en las conversaciones |
| Esc | Detener la respuesta (o la memoria que se está redactando) |
| Ctrl+, | Ajustes |
| Ctrl+S | Guardar las reglas (pestaña Reglas) |
| Tab, Shift+Tab | Pasar entre los cuadros de texto, listas y botones; Espacio o Enter pulsa el que tiene el foco |

## Problemas

| Lo que ves | Qué hacer |
|---|---|
| La línea de estado dice «Ollama no responde en 127.0.0.1:11434» | Ollama no está corriendo: `systemctl start ollama`, u `ollama serve` en una terminal. Citadel vuelve a comprobar cada pocos segundos y la línea pasa sola a «Ollama conectado». |
| La lista de modelos está vacía | Ollama todavía no tiene modelos: ejecuta `ollama pull qwen3:8b` (u otro modelo) y abre la lista otra vez. |
| Un modelo aparece con «(sin Razonar)» y el botón Razonar está atenuado | Ese modelo no puede razonar. Elige otro, como Qwen3, para usar Razonar. |
| Las respuestas son muy lentas | El modelo corre en el procesador, o no entra en la memoria de la tarjeta gráfica. Prueba un modelo más chico; la primera respuesta tras abrir incluye además el tiempo de carga del modelo. |
| El modelo olvida el principio de una conversación larga o de un adjunto grande | Su ventana de contexto es chica: crea una variante con un `num_ctx` mayor. |
| «SSH a … falló» o «no respondió en 20 s» | Revisa el destino, que la otra computadora acepte SSH y que `ssh <destino>` funcione en una terminal sin pedir contraseña. |
| `/save` dice «El modelo no devolvió un JSON válido.» | Los modelos chicos a veces fallan; prueba `/save` otra vez o con otro modelo. No se escribió nada. |
| «Ollama devolvió una respuesta que no se entiende.» | Lo que responde en `127.0.0.1:11434` no es Ollama, o es una versión muy vieja. |
| Falla otra cosa | Los detalles están en `~/.local/state/citadel/citadel.log`. |

## Archivos

| Qué | Dónde |
|---|---|
| Programa | `/usr/bin/citadel` y `/usr/libexec/citadel/install-update` (lo que instala una actualización), con la entrada del menú, los íconos, la página de manual (`man citadel`) y las guías en `/usr/share/doc/citadel` |
| Ajustes (idioma, modelo, Razonar, carpeta de memorias, ubicación de Ollama y destino SSH, apariencia, color, «Abrir después de exportar», tamaño de la ventana, fecha de la última búsqueda de actualizaciones) | `~/.config/citadel/settings.ini` |
| Reglas | `~/.config/citadel/rules.md` |
| Conversaciones | `~/.local/share/citadel/conversations/`, un archivo JSON cada una |
| Memorias (carpeta por defecto) | `~/.local/share/citadel/memories/`, con `_index.md` |
| Registro de errores, si algo falla | `~/.local/state/citadel/citadel.log`; al superar 512 KB se renombra `citadel.old.log` |

Las conversaciones son JSON comunes en el mismo formato que las versiones para Windows y macOS, así se pueden copiar
entre las tres.

<!-- end of the user guide -->

## Notas técnicas

- C (gnu11) con GTK 4, libsoup 3 para HTTP, json-glib y GnuTLS (la firma de las actualizaciones). Las respuestas llegan
  de `/api/chat` como un objeto JSON por línea en el bucle principal de GLib; Detener cancela la petición, lo que cierra
  la conexión, y Ollama cancela la generación. También se manejan los modelos que escriben su razonamiento entre
  etiquetas `<think>`, aunque una etiqueta llegue partida entre dos trozos de la respuesta.
- Ollama responde con un error a una consulta con `"think": true` para un modelo sin esa capacidad. Citadel lee las
  capacidades de `/api/show` y manda `"think": false` a esos modelos, esté como esté el botón Razonar.
- `/save` pide JSON al modelo (`"format": "json"`) sin razonar y con un tope de 3000 tokens. Citadel pasa el nombre a
  kebab-case, reescribe la línea `_Updated` con la fecha y el modelo reales, y reemplaza la línea vieja del mismo
  archivo en el índice en lugar de agregar otra.
- El túnel SSH ejecuta `ssh -N` con `BatchMode=yes`, `ExitOnForwardFailure=yes` y keepalives cada 15 segundos; Citadel
  espera a que el extremo local acepte conexiones antes de enviar. El núcleo termina ssh cuando termina Citadel
  (`PR_SET_PDEATHSIG`).
- Los archivos se escriben en un archivo temporal que se vuelca al disco antes de reemplazar al viejo, así un corte de
  luz nunca deja media conversación.
- Lo que la versión para Windows hace y esta no: en Wayland una ventana no puede elegir su lugar en la pantalla, así que
  solo se guardan su tamaño y si estaba maximizada; el ícono de la barra de tareas es el instalado (en Wayland el
  escritorio lo toma de la entrada del menú), así que el color se aplica dentro de las ventanas de Citadel.

## Compilar

```sh
sudo apt install build-essential pkg-config libgtk-4-dev libjson-glib-dev libsoup-3.0-dev libgnutls28-dev librsvg2-bin
make            # build/bin/citadel
make check      # la autoprueba y la auditoría del código
make deb        # out/citadel_<versión>_amd64.deb (necesita dpkg-dev)
make test-helper TEST_KEY=<base64>   # build/test/install-update, que solo confía en una clave de prueba (no se instala)
```

`make shots` dibuja las imágenes de este README a partir de datos de demostración (`tools/make_demo.py`, que también da
el estado de Ollama que muestran) en una pantalla virtual (necesita Xvfb, no Ollama), y `make guides` escribe las guías de usuario en `docs/` a partir de los
tres README (necesita python3-docx y LibreOffice). La versión se fija en un solo lugar, `src/version.h`.

Probado con: Linux Mint 22.3 (núcleo 6.8), GCC 13.3, GTK 4.14.5, Ollama 0.40.19 con qwen3:0.6b y smollm2:135m, en el
escritorio Cinnamon 6.6 (X11), en una pantalla X11 virtual (Xvfb) y en Weston 13 (Wayland). Las pruebas usaron esos dos
modelos chicos, para que sean rápidas; qwen3:8b, el recomendado arriba, no estuvo entre ellos. Debian, Ubuntu, GNOME y
KDE se probarán más adelante.

## Pruebas

- `citadel --selftest=REGISTRO` (lo corre `make check`) comprueba, sin ventana y con datos descartables, que cada texto
  de la interfaz esté en los tres idiomas con los mismos marcadores, las etiquetas `<think>` partidas entre trozos de una
  respuesta, las codificaciones de los adjuntos, las conversaciones escritas y releídas (también una escrita por la
  versión para Windows), la búsqueda, la exportación a Markdown (contra el archivo esperado), la carpeta de memorias, lo
  que va al modelo, las versiones, las publicaciones, la firma del autor, la copia privada desde la que se instala
  una actualización y la versión que esa copia tiene que ser.
- `make check-ollama MODEL=<nombre>` agrega pruebas de punta a punta de las funciones principales contra Ollama: los
  modelos, una respuesta sin Razonar y con Razonar, Detener, `/save` (archivo, línea del índice, sin marca de orden de
  bytes) y `/mem`.
- `sh tools/check_window.sh x11|wayland <modelo>` abre la ventana real en una pantalla privada, escribe una pregunta, la
  envía con Enter y espera a que se guarde la respuesta.
- `tools/audit_sources.py` revisa las cabeceras de licencia, los comentarios en inglés, los fines de línea, la versión en
  un solo lugar, los tres idiomas de cada texto, y que no haya código muerto.
- `citadel --shot=ARCHIVO.png` dibuja una ventana en una imagen (`--window=main|settings|about|save|update`,
  `--tab=0..3`, `--lang`, `--theme`, `--accent`, `--size=ANCHOxALTO`, `--search=TEXTO`, `--model=NOMBRE`), con la
  carpeta de `--data` mostrada como la predeterminada y el estado de Ollama que da el `shot.json` de esa carpeta;
  `--memory-folder DIR` usa otra carpeta de memorias por una vez.

## Licencia

Copyright (C) 2026 Gabriel Castiglia. Citadel es software libre: puedes redistribuirlo o modificarlo bajo los términos de
la Licencia Pública General de GNU, solo la versión 2 (GPL-2.0-only), publicada por la Free Software Foundation. Se
distribuye SIN NINGUNA GARANTÍA. Ver [`LICENSE`](LICENSE) para el texto completo.

Citadel usa [Ollama](https://ollama.com) (licencia MIT) para ejecutar los modelos, que se descargan aparte bajo sus
propias licencias.
