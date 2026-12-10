Translated from PLAYING.md at commit e265eca27fce1cf2b09bacfa80de3f9ff433f378

# Jugar a Pokémon Stars Deluxe

Stars Deluxe es Pokémon Ultra Sun en una sola pantalla 16:9, con los menús redibujados en HD. Es
un proyecto de fans no oficial y no contiene archivos del juego: necesitas tu propia copia del juego.

## Qué necesitas

- Un móvil o una consola portátil Android (Android 10 o posterior), un Mac con Apple silicon o un PC
  con Windows 10/11 de 64 bits (versión de la comunidad hecha por HXW: mira más abajo). En un móvil, los
  botones en pantalla hacen de mando (mira el paso 6 de la instalación en Android); en un Mac o un PC usa
  un mando o el teclado. Creado y probado en la AYN Thor y en Mac con chip M; puede que funcione en otros
  dispositivos, pero no se han probado tanto.
- Tu propia copia de **Pokémon Ultra Sun (USA)**, volcada desde tu propio cartucho o tu propia compra
  digital, y su **actualización v1.2**, las dos descifradas. No se incluyen y nunca deben compartirse:
  Stars Deluxe no proporciona archivos del juego ni enlaza a ellos.
  Si al instalar aparece "CIA is encrypted" (el CIA está cifrado), o al iniciar aparece "Encrypted
  applications are not supported" (no se admiten aplicaciones cifradas), ese archivo sigue cifrado:
  descífralo en tu propia 3DS modificada con GodMode9 (pulsa A sobre el archivo y luego
  "Decrypt file (SD output)"; la copia se guarda en `/gm9/out`), o vuelve a volcarlo siguiendo la guía
  de volcado de 3ds.hacks.guide. El porqué: la entrada
  [game loading changes](https://azahar-emu.org/blog/game-loading-changes/) de Azahar.
- La descarga de Stars Deluxe para tu dispositivo, solo desde la página de versiones (releases) del proyecto.

## Instalar en Android

1. Descarga `StarsDeluxe-<version>.apk` desde la página de versiones. Permite a tu gestor de archivos o
   a tu navegador "install unknown apps" (instalar aplicaciones desconocidas), instálala y después ya
   puedes volver a desactivar ese permiso.
2. Abre Stars Deluxe: Get started (Empezar), permite el acceso a los archivos y luego **Select User
   Folder** (Seleccionar carpeta de usuario). En el selector ve a la raíz de tu almacenamiento, crea una
   carpeta nueva llamada `StarsDeluxe` y úsala. (Puede que el selector se abra dentro de la carpeta de
   otra app, como la carpeta `3ds` de Azahar: no uses esa, o las dos apps compartirían partidas guardadas
   y ajustes). Luego **Applications** (Aplicaciones): la carpeta donde está tu archivo del juego Ultra Sun.
3. Instala la actualización v1.2: en la pantalla de inicio de la app, **Options (…) > Install CIA
   file** (Opciones (…) > Instalar archivo CIA), y elige tu archivo de la actualización v1.2. Deja libre
   aproximadamente 1 GB y espera al mensaje de que se ha instalado correctamente. Hasta que la
   actualización esté instalada del todo, la app se queda en su pantalla de inicio en vez de arrancar el
   juego (si una instalación se interrumpió, vuelve a instalarla sin más); cuando lo esté, Stars Deluxe
   arranca Ultra Sun por sí sola.
4. No hay que copiar nada más: la app coloca el plugin de Stars Deluxe por sí sola y lo actualiza
   cuando instalas una versión más nueva de la app. (Si sustituiste el plugin por una compilación tuya,
   la app no toca la tuya).
5. ¿Funciona? Verás la pantalla de título de Stars Deluxe con el cielo nocturno y su propia música.
   Si en su lugar arranca el juego normal, Stars Deluxe te dice en pantalla por qué (normalmente falta la
   actualización v1.2: si tocas el juego en la lista, arranca aunque no tenga la actualización).
6. En un móvil, los botones en pantalla aparecen solos cuando no hay ningún mando conectado. Si no
   aparecen (algunos móviles dicen tener un mando integrado), pulsa **Back** (Atrás) (o desliza hacia
   atrás desde el borde de la pantalla) mientras juegas para abrir el menú lateral y luego **Overlay
   Options > Show Controller Overlay** (Opciones de superposición > Mostrar controles en pantalla). A
   partir de ahí se queda activado; el mismo interruptor vuelve a ocultarlos.

**Actualizar:** instala el APK nuevo encima del antiguo. No desinstales antes. Tus partidas guardadas
están en la carpeta `StarsDeluxe`; haz una copia de seguridad antes de cada actualización (mira más abajo).

## Instalar en macOS (Apple silicon)

Necesitas un Mac con Apple silicon (M1 o posterior) y macOS 13.4 (Ventura) o posterior; los Mac con
Intel no pueden ejecutar esta versión.

1. Descomprime `StarsDeluxe-<version>-macOS.zip` y mueve `Stars Deluxe.app` a Applications
   (Aplicaciones).
2. La app no está firmada con una cuenta de desarrollador de Apple, así que el primer inicio se
   bloquea: abre System Settings > Privacy & Security (Ajustes del Sistema > Privacidad y seguridad) y
   haz clic en "Open Anyway" (Abrir igualmente) debajo del mensaje de Stars Deluxe. Solo hace falta una
   vez. (Si macOS dice que la app "is damaged" (está dañada), ejecuta
   `xattr -dr com.apple.quarantine "/Applications/Stars Deluxe.app"` en Terminal).
3. Instala la actualización v1.2: **File > Install Game Update...** (Archivo > Instalar actualización
   del juego...) y elige el `.cia` de la actualización (o arrastra el `.cia` a la ventana). Luego añade
   tu juego y arráncalo. El plugin se coloca automáticamente, igual que en Android.
4. Tus datos (partidas guardadas, ajustes) están en `~/Library/Application Support/Stars Deluxe`,
   separados de cualquier Azahar que tengas.

**Actualizar (Mac):** cierra Stars Deluxe, sustituye `Stars Deluxe.app` en Applications por la nueva y
ábrela (puede que macOS vuelva a pedir "Open Anyway" una vez más). Tus partidas guardadas y tus ajustes se
conservan; el plugin nuevo se coloca en el primer inicio.

Si después de "Open Anyway" sigue sin abrirse, comprueba el chip y la versión de macOS en Apple menu >
About This Mac (menú Apple > Acerca de este Mac). Si eso está bien y la app se cierra sola, los Crash
Reports (informes de fallos) de la app Console (Consola) (la entrada "azahar" más reciente) y
`azahar_log.txt` de `~/Library/Application Support/Stars Deluxe/log/` nos dicen por qué: adjunta los dos
a tu informe.

## Instalar en Windows (versión de la comunidad)

> **Versión de la comunidad hecha por HXW.** Stars Deluxe para Windows es un port de la comunidad hecho
> por HXW (Waysel07 en GitHub), no algo que nos propusiéramos hacer nosotros. HXW creó el port y desde
> entonces ha hecho la mayor parte del trabajo en Windows: mantenerlo en una sola ventana, el arreglo de
> la pantalla completa, que la interfaz HD se vea al capturar la ventana (OBS, directos de Discord) y la
> compatibilidad con pantallas ultrapanorámicas 21:9. Se ha probado menos que Android y Mac, así que no es
> perfecto: si algo se ve mal, publica en #bug-reports con "Windows" en el título y adjunta
> `azahar_log.txt` (mira más abajo).

Necesitas Windows 10 u 11 de 64 bits y una GPU con OpenGL 4.3 o Vulkan.

Stars Deluxe para Windows es una app independiente (Azahar con el mod integrado), no un mod para un
Azahar que ya tengas: no pongas el zip ni sus archivos en la carpeta `mods` o `load` de Azahar.

1. Descomprime `StarsDeluxe-<version>-windows.zip` donde quieras (por ejemplo `C:\Games`) y abre
   `Stars Deluxe.exe`. No está firmado, así que puede que SmartScreen diga "Windows protected your PC"
   (Windows protegió su PC): haz clic en **More info > Run anyway** (Más información > Ejecutar de todas
   formas). Solo hace falta una vez.
2. Instala la actualización v1.2: **File > Install Game Update...** y elige el `.cia` de la
   actualización (o arrastra el `.cia` a la ventana). Luego añade tu juego y arráncalo. El plugin se
   coloca automáticamente.
3. Tus datos (partidas guardadas, ajustes) están en `%APPDATA%\Stars Deluxe`, separados de cualquier
   Azahar que tengas. Si prefieres tenerlo todo junto al exe (una instalación portable), crea una carpeta
   llamada `user` al lado de `Stars Deluxe.exe` antes del primer inicio.

**Actualizar (Windows):** cierra Stars Deluxe, descomprime la versión nueva encima de la carpeta antigua
(o en una nueva) y ábrelo. Tus partidas guardadas y tus ajustes se conservan; el plugin nuevo se coloca
en el primer inicio. Si se cierra solo, adjunta `azahar_log.txt` de `%APPDATA%\Stars Deluxe\log\` a tu
informe.

## Los dos legendarios

En Stars Deluxe, el Cosmog del posjuego evoluciona en **Lunala** (Cosmoem a nivel 53), así que una
partida de Ultra Sun puede tener a Solgaleo y a Lunala. Puede que herramientas de partidas como PKHeX
digan que ese Lunala es imposible en Ultra Sun, y que Pokémon Bank / HOME lo rechace; en el juego funciona
como cualquier otro Pokémon.

## Legendarios variocolor

Los legendarios y los Ultraentes contra los que combates (Necrozma, Solgaleo, los Tapus...) y los regalos
como Código Cero pueden ser variocolor en Stars Deluxe: guarda delante de uno y reinicia para buscarlo.
Pulsa **Select** para abrir el menú de Stars Deluxe, donde **Shiny odds** (Probabilidad de variocolor)
fija la probabilidad por tirada (1 entre 8192, 4096 como en el juego original, 2048, 1365 como con el
Amuleto Iris, 1024 o 512); el Amuleto Iris sigue sumando sus tiradas extra encima. Puede que PKHeX diga
que un legendario variocolor de la historia es imposible; en el juego es un Pokémon normal.

## Tu partida guardada

El juego guarda dentro de la carpeta de la app, en
`sdmc/Nintendo 3DS/<zeros>/<zeros>/title/00040000/001b5000/data/00000001/main`.
Guarda una copia de `main` en un lugar seguro, sobre todo antes de instalar una actualización.

## Trae tu propia partida guardada

¿Ya juegas a Ultra Sun en una 3DS? Puedes continuar esa aventura en Stars Deluxe si tienes una copia de
seguridad de **tu propia** partida hecha con un gestor de partidas como Checkpoint o JKSM. Una copia de
seguridad de Ultra Sun es un único archivo llamado `main` (445.440 bytes). Stars Deluxe usa el mismo
archivo: no hay que convertir nada. Nunca descargues ni compartas partidas guardadas de otras personas.

**Antes de empezar**

- Arranca el juego en Stars Deluxe una vez y guarda, para que exista la carpeta de partidas guardadas.
- Haz una copia del `main` que ya está ahí (tu progreso en Stars Deluxe). Al copiar encima tu partida de
  la 3DS, se sustituye.

**Android (AYN Thor y otros)**

1. Cierra Stars Deluxe.
2. Abre la carpeta de partidas guardadas: en la app, abre el menú del juego y elige **Open Save Data
   Folder** (Abrir carpeta de datos de guardado), o ve a
   `StarsDeluxe/sdmc/Nintendo 3DS/<long folder>/<long folder>/title/00040000/001b5000/data/00000001/`
   (los nombres de las dos carpetas largas son todo ceros).
3. Copia el `main` de tu copia de seguridad en esa carpeta, sustituyendo el que hay.
4. Arranca el juego. Continue (Continuar) en la pantalla de título carga a tu entrenador y tu equipo.

**macOS**

1. Cierra Stars Deluxe.
2. En la lista de juegos, haz clic derecho en Ultra Sun y elige **Open > Save Data Location** (Abrir >
   Ubicación de los datos de guardado) (o usa File > Open Stars Deluxe Folder > SDMC (Archivo > Abrir
   carpeta de Stars Deluxe > SDMC) y ve a `Nintendo 3DS/.../title/00040000/001b5000/data/00000001/`).
3. Copia ahí el `main` de tu copia de seguridad, sustituyendo el que hay, y arranca el juego.

**Windows**

1. Cierra Stars Deluxe.
2. En la lista de juegos, haz clic derecho en Ultra Sun y elige **Open > Save Data Location** (o abre
   `%APPDATA%\Stars Deluxe\sdmc\Nintendo 3DS\` y ve a `.../title/00040000/001b5000/data/00000001/`).
3. Copia ahí el `main` de tu copia de seguridad, sustituyendo el que hay, y arranca el juego.

**Volver a llevarla a tu 3DS.** La partida sigue siendo una partida normal de Ultra Sun: el plugin de
Stars Deluxe cambia lo que ves, nunca el archivo de guardado. Copia `main` desde la misma carpeta y
restáuralo con tu gestor de partidas. Conserva la copia de seguridad original de tu 3DS hasta que hayas
comprobado el juego en la consola.

**Qué se ha probado** (27 nov 2026, AYN Thor): una partida de Ultra Sun de una consola real (EE. UU.,
juego v1.2) copiada como se explica arriba cargó con su entrenador, su equipo y su tiempo de juego;
guardar en Stars Deluxe y volver a copiar el archivo fuera dio una partida válida que volvió a cargar.
Las partidas también se pueden pasar entre las versiones de Android y Mac. Sin probar todavía: restaurarla
en una 3DS real, partidas de cartuchos europeos o japoneses y partidas de la versión 1.0 del juego. Usa
una partida de Ultra Sun: Ultra Moon es un juego distinto y no es compatible.

## Controles

Todo lo que el juego hace en su pantalla inferior (táctil) está en los botones y la pantalla superior.

| Dónde | Botón | Qué hace |
|---|---|---|
| Mundo | X | Menú (un panel a la derecha; el escenario sigue a la vista) |
| Mundo | Y | Ride Pager |
| Mundo | R + Y | Guardado rápido (un pequeño aviso "Saved · time" (Guardado · hora) arriba a la derecha) |
| Mundo | ZR | Mapa (el mapa de Rotom del juego, en grande; puedes caminar con él abierto, B lo cierra) |
| Mundo | Arriba (Mac: también un clic en el juego) | Hablar con Rotom cuando aparece "Rotom wants to talk" (Rotom quiere hablar); Izquierda / Derecha eligen sus respuestas |
| Combate | Cruceta | Comandos en un rombo: arriba Fight (Luchar), derecha Bag (Mochila), abajo Run (Huir), izquierda Pokémon |
| Combate, movimientos | Cruceta, A | Los movimientos en el mismo rombo; A usa el que está resaltado |
| Combate, movimientos | L | La descripción del movimiento |
| Combate, movimientos | R | Activar/desactivar Z-Power o Megaevolución (el nombre del Movimiento Z aparece encima) |
| Mochila | L / R | Bolsillo |
| Equipo, PC | Y | Mover un Pokémon / sus datos |
| PC | L / R | Caja anterior / siguiente; si lo mantienes, sigue pasando (una caja por cada vuelta de la propia animación del juego) |
| Pokémon Refresh | ZL mantenido + palanca C | Acariciar: la mano frota al Pokémon |
| Pokémon Refresh | Y | Abrir / cerrar la bandeja de Poké Bean |
| Pokémon Refresh | Izquierda / Derecha, A | Con la bandeja abierta: la mano sobre un Poké Bean, A se lo da |
| Pokémon Refresh | X, luego Izquierda / Derecha, A | Cambiar de Pokémon (A sobre el elegido) |
| Pokémon Refresh | B | Cerrar la bandeja, o salir |
| En cualquier sitio | L + R (teclado de Mac: F9) | Mostrar la propia pantalla inferior del juego (va pasando por desactivada, pequeña, grande); en el Poké Finder, la cámara del Photo Club y el Mantine Surf solo F9, porque ahí L/R son del juego |
| En cualquier sitio | ZL | Tocar la pantalla inferior en el cursor (la palanca C lo mueve) |

Las pocas pantallas del juego que aún no tienen versión HD muestran solas la pantalla inferior en una
ventana; L + R lo hace a mano.

**Inkay → Malamar** necesita la consola boca abajo mientras Inkay sube de nivel (Nv. 30+). En Android,
pon el dispositivo boca abajo; usa el sensor de movimiento real. En un ordenador (Mac o Windows), mantén
pulsado el botón derecho del ratón sobre la imagen del juego, arrastra hacia arriba en línea recta unos
160 px (un cuarto de vuelta; arrastrar más no pasa nada, la inclinación se detiene ahí) y sigue
manteniéndolo mientras le das a Inkay su Caramelo Raro o ganas el combate que le hace subir de nivel. Si
no evoluciona, prueba lo mismo arrastrando hacia abajo en línea recta.

## Ajustes (`usum-onescreen.ini`)

Se leen cuando arranca el juego. Los útiles:

- `party_bar = menu` (por defecto, `[battle]`): la barra del equipo debajo de tu Pokémon en combate solo
  se muestra mientras eliges un comando (también se aparta durante los ataques); `always` la deja siempre
  visible y `off` no la muestra nunca (el comando Pokémon sigue mostrando tu equipo).
- `battle_size = medium` (por defecto, `[battle]`): `small` dibuja la interfaz de combate (placas, barra
  del equipo, menús de comandos y movimientos, mensajes) al 80 %, cada parte hacia su propia esquina.
  `minimal` dibuja una barra fina por Pokémon en lugar de las placas: nombre, nivel, PS (con los números en
  tu lado), una etiqueta de estado y la estrella de variocolor; sin tipos, cambios de características ni
  barra del equipo. También está en las opciones del juego (X menu > Options (menú X > Opciones)), como
  "Battle Size" (Tamaño de combate) (Medium / Small / Minimal (Mediano / Pequeño / Mínimo)), debajo de
  los ajustes propios del juego.
- `fps60 = field` (por defecto): 60 fotogramas por segundo mientras caminas por el mundo (los combates,
  los menús, los eventos y montar en un Pokémon del Ride Pager se quedan a 30, como los hizo el juego).
  Ejecuta la lógica del juego el doble de veces, así que necesita el reloj de la CPU emulada de la app al
  200% y la resolución a 4x o menos (los dos son los valores por defecto de la app; con 6x o más baja de 60
  incluso en la Thor, y ahí OpenGL va más lento que Vulkan); al 100% la Thor solo llegó a 35-39 fps.
  `fps60 = off` para los 30 propios del juego.
- `edge_blur = on` (por defecto) u `off` (experimental): el desenfoque suave del juego en los bordes de la
  pantalla; con las resoluciones más altas del emulador se ve como un borde fantasma. `off` lo omite (es
  nuevo; avísanos si algo se ve mal con él).
- `fps60_player = smooth` (por defecto) o `steady`: con los 60 fps activados, las extremidades de tu
  propio personaje también se mueven a 60; `steady` las deja a los 30 propios del juego (la cámara y el
  movimiento se quedan a 60), si prefieres ese aspecto.
- `instant_text`, `battle_messages`, `battle_bars`: texto y combates más rápidos.
- `glyphs`: los iconos de los botones (3ds, xbox, playstation, nintendo).
- `save_key`, `pc_key`, `map_key`, `panel_key`, `touch_key`: los atajos de arriba.

Borra el archivo para volver a los valores por defecto.

## Limitaciones conocidas

- No hay juego en línea (combate / intercambio de Festival Plaza, Quick Link, QR Scanner).
- Algunas pantallas que se usan poco siguen siendo las propias del juego, mostradas en una ventana: el
  selector de forma de la búsqueda de la Pokédex, las islas de Poké Pelago, el Photo Album (sus menús en
  la esquina, la foto a la vista), Pokémon Refresh y el mapa de Rotom.
- En los móviles, la mayoría de las pantallas HD aún no son táctiles. Los toques funcionan en los comandos
  de combate, los movimientos, los objetivos, la lista de Pokémon y la Mochila, el menú X, el Ride Pager,
  las opciones, el aprendizaje de movimientos, el Equipo (su lista y sus opciones), la Mochila (toca un
  objeto y vuelve a tocarlo para abrirlo; las dos mitades del nombre del bolsillo cambian de bolsillo), el
  cuadro de mensajes del mundo (como A) y las listas de opciones, y el teclado HD para nombres; en el resto
  del combate y del mundo un toque no hace nada (usa los botones en pantalla, mira el paso 6 de la
  instalación en Android; con la pantalla inferior del juego mostrada con L + R, los toques funcionan en
  ella). El juego solo se juega en horizontal.
- La pantalla HD del PC es la vista de Pokémon. Su modo de objetos y la Battle Box son los propios del
  juego: pulsa L + R para mostrar la pantalla del juego y luego X cambia entre los tres (Pokémon, objetos,
  Battle Box); L + R otra vez cuando acabes.
- El + del Ride Pager (una montura en la cruceta) también se configura en la propia pantalla del juego:
  L + R y luego toca +.
- Abrir la Pokédex tarda unos 4 segundos; la mayor parte es la propia animación de apertura del juego.
- Los nuevos menús HD solo están en inglés. Si eliges otro idioma al empezar una partida nueva, el texto
  propio del juego (nombres, diálogos, descripciones) lo sigue, pero las etiquetas de nuestros menús se
  quedan en inglés, y puede que algunas no se lean bien.
- Cuando se saca a un Pokémon, la cámara puede cortar mientras aún está en pleno salto (un Pokémon grande
  durante un fotograma) o después de que uno pequeño haya bajado por debajo del primer plano. Es el propio
  ritmo del juego.
- Se han comprobado combates contra Pokémon salvajes, SOS, contra entrenadores en individuales y dobles,
  en un Battle Royal (cuyas cuatro barras de PS pequeñas son las propias del juego) y en los combates
  múltiples del Árbol Batalla (donde eliges los objetivos en la propia pantalla del juego, mostrada en la
  esquina). Con dos rivales, las tarjetas de objetivo dicen lo eficaz que es el movimiento elegido solo
  por tipo (una habilidad como Levitación no se tiene en cuenta), y desde las tarjetas HD solo se puede
  elegir como objetivo a los rivales (la propia pantalla del juego, con L + R, puede elegir a tu compañero).
- Las pantallas que no tienen versión HD muestran en grande la propia pantalla del juego (el mapa de
  vuelo); Pokémon Refresh, el Photo Album, los mapas y Festival Plaza la muestran centrada.

## Informar de errores

Informa de los errores de Stars Deluxe en la página de Issues de GitHub de este proyecto (el formulario
"Bug report" (Informe de error)), no a Azahar ni al plugin USUM One Screen: sus desarrolladores no dan
soporte a esta versión modificada. Di qué dispositivo usas, la versión de la app, qué hiciste y qué
viste; una captura de pantalla ayuda. Añade los registros: en Android, mientras el juego está en marcha,
pulsa Back (o desliza desde el borde de la pantalla) para abrir el menú del juego y elige **Export logs**
(Exportar registros). Guarda un zip, llamado `report-<date>-<time>.zip`, en la carpeta `reports` dentro de
la carpeta que elegiste como carpeta de usuario de Stars Deluxe (ábrela con la app Archivos del móvil;
contiene los registros y los ajustes, no partidas guardadas). Si la app se cierra antes de que puedas
llegar a ese menú, envía los propios archivos: `log/azahar_log.txt` y `log/azahar_log.old.txt` de tu
carpeta de usuario de Stars Deluxe (cada inicio mueve el registro de la sesión anterior a `.old`, así que
cógelos justo después del cierre), además de `sdmc/usum-onescreen.log`. En macOS, adjunta
`usum-onescreen.log` y `usum-onescreen.ini` de `~/Library/Application Support/Stars Deluxe/sdmc/` y
`azahar_log.txt` de su carpeta `log/`.
¿Has reiniciado el juego desde el error? `usum-onescreen.prev.log`, junto a `usum-onescreen.log`, es el
registro de la sesión anterior (desde beta.10).
Nunca adjuntes ni enlaces archivos del juego, partidas guardadas del juego de otra persona ni claves.

## Sin soporte, pero se ha informado de que funciona

- **Steam Deck / PC con Linux con Waydroid** (un tester, 2 dic): solo arranca con **Settings > Graphics >
  Graphics API: OpenGL ES** (Ajustes > Gráficos > API gráfica: OpenGL ES) (con Vulkan se cierra al
  arrancar). La app de Android funciona ahí mediante traducción ARM, así que espera que vaya más lenta que
  en un móvil o una consola portátil. Botones: asígnalos en Settings > Controls (Ajustes > Controles)
  (pulsa cada botón cuando te lo pida; un teclado o los controles de la Deck, tal como los presenta
  Waydroid, deberían funcionar igual).

## Rendimiento (AYN Thor, resolución 4x)

El mundo va a 60 fps (59.5-59.7 medidos en las pruebas de regresión en la Thor); los combates y los menús
van a los 30 fps propios del juego. El primer combate contra un Pokémon salvaje después de abrir la app
puede dar un pequeño tirón al empezar (el emulador prepara el código del combate una vez); los encuentros
siguientes empiezan con fluidez. Más de setenta pruebas de 30 minutos y una sesión de 38.8 horas pasaron
sin que se acumularan ralentizaciones. En móviles con una GPU por debajo de la gama de la Thor (Adreno por
debajo de 730, Mali más antiguas, PowerVR), la app empieza a 2x sin filtro de texturas; si pones tú un
valor, se mantiene. Si tu dispositivo va justo, baja primero la resolución a 1x o 2x en los ajustes de la
app (una Switch con Android pasó de unos 15 a 25-30 fps así); `fps60 = off` en `usum-onescreen.ini` da los
30 fps originales del juego en todas partes.

## Gracias, beta testers

Gracias a los beta testers del Discord de Stars Deluxe: vuestros informes, clips y registros están detrás
de muchos de los arreglos de cada versión.

- **HXW (Waysel07)**, por crear la versión de Windows y todos los arreglos de Windows desde entonces.
