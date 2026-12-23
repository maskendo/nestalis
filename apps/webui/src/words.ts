// The interface's words in every language: English | Español | Deutsch | Français | 中文.
// One line per text, the columns separated by " | ". A missing column stays in English.
import { addWords, type Lang } from './i18n';
import postWords from './postwords.json';

const TABLE = `
%1 % | %1 % | %1 % | %1 % | %1%
%1 h %2 min | %1 h %2 min | %1 h %2 min | %1 h %2 min | %1 小时 %2 分
%1 min | %1 min | %1 min | %1 min | %1 分钟
%1 s | %1 s | %1 s | %1 s | %1 秒
%1 € | %1 € | %1 € | %1 € | %1 €
%1 m | %1 m | %1 m | %1 m | %1 米
1 hole | 1 taladro | 1 Loch | 1 trou | 1 个孔
%1 holes | %1 taladros | %1 Löcher | %1 trous | %1 个孔
1 kind | 1 tipo | 1 Sorte | 1 type | 1 种
%1 kinds | %1 tipos | %1 Sorten | %1 types | %1 种
1 part | 1 pieza | 1 Teil | 1 pièce | 1 个零件
%1 parts | %1 piezas | %1 Teile | %1 pièces | %1 个零件
1 part added. | 1 pieza añadida. | 1 Teil hinzugefügt. | 1 pièce ajoutée. | 已添加 1 个零件。
%1 parts added. | %1 piezas añadidas. | %1 Teile hinzugefügt. | %1 pièces ajoutées. | 已添加 %1 个零件。
1 part does not fit | 1 pieza no cabe | 1 Teil passt nicht | 1 pièce ne rentre pas | 1 个零件放不下
%1 parts do not fit | %1 piezas no caben | %1 Teile passen nicht | %1 pièces ne rentrent pas | %1 个零件放不下
1 part does not fit on the sheet. | 1 pieza no cabe en la chapa. | 1 Teil passt nicht auf die Tafel. | 1 pièce ne rentre pas dans la tôle. | 1 个零件放不进板材。
%1 parts do not fit on the sheet. | %1 piezas no caben en la chapa. | %1 Teile passen nicht auf die Tafel. | %1 pièces ne rentrent pas dans la tôle. | %1 个零件放不进板材。
%1 parts on sheets of %2 × %3 mm. | %1 piezas en chapas de %2 × %3 mm. | %1 Teile auf Tafeln von %2 × %3 mm. | %1 pièces sur des tôles de %2 × %3 mm. | %1 个零件，板材 %2 × %3 毫米。
%1 is not a Nestalis project. | %1 no es un trabajo de Nestalis. | %1 ist kein Nestalis-Auftrag. | %1 n'est pas un travail Nestalis. | %1 不是 Nestalis 任务。
Add | Añadir | Hinzufügen | Ajouter | 添加
Add DXF or SVG drawings, or drop them here. Everything stays on your device. | Añade dibujos DXF o SVG, o suéltalos aquí. Todo se queda en tu equipo. | Füge DXF- oder SVG-Zeichnungen hinzu oder lege sie hier ab. Alles bleibt auf deinem Gerät. | Ajoutez des dessins DXF ou SVG, ou déposez-les ici. Tout reste sur votre appareil. | 添加 DXF 或 SVG 图纸，或拖放到这里。所有数据都留在你的设备上。
Add drawings | Añadir dibujos | Zeichnungen hinzufügen | Ajouter des dessins | 添加图纸
Add drawings or open a job… | Añadir dibujos o abrir un trabajo… | Zeichnungen hinzufügen oder Auftrag öffnen… | Ajouter des dessins ou ouvrir un travail… | 添加图纸或打开任务…
Add some parts first. | Primero añade alguna pieza. | Füge zuerst Teile hinzu. | Ajoutez d'abord des pièces. | 请先添加零件。
Aluminium 1050 | Aluminio 1050 | Aluminium 1050 | Aluminium 1050 | 铝 1050
Aluminium AlMg3 | Aluminio AlMg3 | Aluminium AlMg3 | Aluminium AlMg3 | 铝 AlMg3
Brass | Latón | Messing | Laiton | 黄铜
Cancel | Cancelar | Abbrechen | Annuler | 取消
Changes not nested yet | Cambios sin anidar | Änderungen noch nicht geschachtelt | Modifications pas encore imbriquées | 有未排样的更改
Classic version (the desktop program in the browser) | Versión clásica (el programa de escritorio en el navegador) | Klassische Version (das Desktop-Programm im Browser) | Version classique (le programme de bureau dans le navigateur) | 经典版（浏览器中的桌面程序）
Close | Cerrar | Schließen | Fermer | 关闭
Cold-rolled steel DC01 | Acero laminado en frío DC01 | Kaltband DC01 | Acier laminé à froid DC01 | 冷轧钢 DC01
Control (postprocessor) | Control (postprocesador) | Steuerung (Postprozessor) | Commande (post-processeur) | 控制系统（后处理器）
Copies | Cantidad | Anzahl | Quantité | 数量
Copies of %1 | Cantidad de %1 | Anzahl von %1 | Quantité de %1 | %1 的数量
Copper | Cobre | Kupfer | Cuivre | 铜
Cost | Coste | Kosten | Coût | 成本
Custom | Personalizado | Benutzerdefiniert | Personnalisé | 自定义
Cut length | Longitud de corte | Schnittlänge | Longueur de coupe | 切割长度
Cutting | Corte | Schneiden | Découpe | 切割
Cutting speed | Velocidad de corte | Schnittgeschwindigkeit | Vitesse de coupe | 切割速度
Cutting time | Tiempo de corte | Schneidzeit | Temps de coupe | 切割时间
Diameter | Diámetro | Durchmesser | Diamètre | 直径
Disc | Disco | Scheibe | Disque | 圆片
Disc Ø%1 | Disco Ø%1 | Scheibe Ø%1 | Disque Ø%1 | 圆片 Ø%1
Download the program | Descargar el programa | Programm herunterladen | Télécharger le programme | 下载程序
Drawings | Dibujos | Zeichnungen | Dessins | 图纸
Drop DXF or SVG drawings here, or add them from your device. | Suelta aquí dibujos DXF o SVG, o añádelos desde tu equipo. | Lege DXF- oder SVG-Zeichnungen hier ab oder füge sie von deinem Gerät hinzu. | Déposez ici des dessins DXF ou SVG, ou ajoutez-les depuis votre appareil. | 把 DXF 或 SVG 图纸拖到这里，或从设备中添加。
Drop the DXF or SVG drawings to add them | Suelta los dibujos DXF o SVG para añadirlos | Lege die DXF- oder SVG-Zeichnungen ab, um sie hinzuzufügen | Déposez les dessins DXF ou SVG pour les ajouter | 松开即可添加 DXF 或 SVG 图纸
Edge margin | Margen al borde | Randabstand | Marge au bord | 边距
Engine: %1 cores | Motor: %1 núcleos | Engine: %1 Kerne | Moteur : %1 cœurs | 引擎：%1 核
Engine: one core | Motor: un núcleo | Engine: ein Kern | Moteur : un cœur | 引擎：单核
Every part fits | Todas las piezas caben | Alle Teile passen | Toutes les pièces rentrent | 所有零件都放得下
Every sheet as DXF | Todas las chapas en DXF | Alle Tafeln als DXF | Toutes les tôles en DXF | 所有板材导出 DXF
Example: brackets and flanges | Ejemplo: soportes y bridas | Beispiel: Halter und Flansche | Exemple : supports et brides | 示例：支架和法兰
Export | Exportar | Exportieren | Exporter | 导出
Find a part | Buscar pieza | Teil suchen | Chercher une pièce | 查找零件
Fit | Ajustar | Einpassen | Ajuster | 适应
Fit the sheet to the screen | Ajustar la chapa a la pantalla | Tafel an den Bildschirm anpassen | Ajuster la tôle à l'écran | 板材适应屏幕
Free software (MIT licence) | Software libre (licencia MIT) | Freie Software (MIT-Lizenz) | Logiciel libre (licence MIT) | 自由软件（MIT 许可证）
Gap between parts | Separación entre piezas | Abstand zwischen Teilen | Écart entre pièces | 零件间距
Height | Alto | Höhe | Hauteur | 高度
Hole Ø | Agujero Ø | Loch Ø | Trou Ø | 孔 Ø
Kerf | Sangría | Schnittfuge | Saignée | 割缝
Language | Idioma | Sprache | Langue | 语言
Lead-in | Entrada | Anfahrweg | Amorce | 引入线
Load the example | Cargar el ejemplo | Beispiel laden | Charger l'exemple | 加载示例
Look for a better one | Buscar uno mejor | Nach einem besseren suchen | Chercher mieux | 继续优化
Looking for a better one · %1 · %2 | Buscando uno mejor · %1 · %2 | Suche nach einem besseren · %1 · %2 | Recherche d'une meilleure · %1 · %2 | 正在优化 · %1 · %2
Machine | Máquina | Maschine | Machine | 机床
Machine cost | Coste de máquina | Maschinenkosten | Coût machine | 机床成本
Material | Material | Material | Matière | 材料
Material used | Aprovechamiento | Materialausnutzung | Utilisation | 材料利用率
More | Más | Mehr | Plus | 更多
Nest | Anidar | Schachteln | Imbriquer | 排样
Nest again | Anidar otra vez | Erneut schachteln | Imbriquer à nouveau | 重新排样
Nest the parts first. | Primero anida las piezas. | Schachtle zuerst die Teile. | Imbriquez d'abord les pièces. | 请先排样。
Nest your parts on the sheet | Anida tus piezas en la chapa | Schachtle deine Teile auf der Tafel | Imbriquez vos pièces sur la tôle | 把零件排到板材上
Nesting | Anidado | Schachtelung | Imbrication | 排样
Nesting settings | Ajustes del anidado | Schachtelungs-Einstellungen | Réglages de l'imbrication | 排样设置
Nesting… | Anidando… | Schachteln… | Imbrication… | 排样中…
New job | Trabajo nuevo | Neuer Auftrag | Nouveau travail | 新任务
No | No | Nein | Non | 不
No closed parts found in %1. | No hay piezas cerradas en %1. | Keine geschlossenen Teile in %1. | Aucune pièce fermée dans %1. | %1 中没有闭合零件。
Not saved yet | Sin guardar todavía | Noch nicht gespeichert | Pas encore enregistré | 尚未保存
One less: %1 | Una menos: %1 | Eins weniger: %1 | Une de moins : %1 | 减少一个：%1
One more: %1 | Una más: %1 | Eins mehr: %1 | Une de plus : %1 | 增加一个：%1
Only DXF and SVG drawings can be added. | Solo se pueden añadir dibujos DXF y SVG. | Nur DXF- und SVG-Zeichnungen können hinzugefügt werden. | Seuls les dessins DXF et SVG peuvent être ajoutés. | 只能添加 DXF 和 SVG 图纸。
Opened %1. | Abierto %1. | %1 geöffnet. | %1 ouvert. | 已打开 %1。
Parts | Piezas | Teile | Pièces | 零件
Pierce time | Tiempo de perforación | Einstechzeit | Temps de perçage | 穿孔时间
Pierces | Perforaciones | Einstiche | Perçages | 穿孔次数
Placing the parts · %1 of %2 | Colocando las piezas · %1 de %2 | Teile werden platziert · %1 von %2 | Placement des pièces · %1 sur %2 | 正在放置零件 · %1 / %2
Program | Programa | Programm | Programme | 程序
Ready to nest | Listo para anidar | Bereit zum Schachteln | Prêt à imbriquer | 可以排样了
Rectangle | Rectángulo | Rechteck | Rectangle | 矩形
Rectangle %1 × %2 | Rectángulo %1 × %2 | Rechteck %1 × %2 | Rectangle %1 × %2 | 矩形 %1 × %2
Rectangle or disc | Rectángulo o disco | Rechteck oder Scheibe | Rectangle ou disque | 矩形或圆片
Remove | Quitar | Entfernen | Retirer | 移除
Remove %1 | Quitar %1 | %1 entfernen | Retirer %1 | 移除 %1
Rename the job | Cambiar el nombre del trabajo | Auftrag umbenennen | Renommer le travail | 重命名任务
Report a problem or ask for something | Avisar de un fallo o pedir algo | Fehler melden oder etwas wünschen | Signaler un problème ou demander quelque chose | 报告问题或提出需求
Result | Resultado | Ergebnis | Résultat | 结果
Reusable remnant · %1 × %2 | Retal reutilizable · %1 × %2 | Wiederverwendbarer Rest · %1 × %2 | Chute réutilisable · %1 × %2 | 可再利用余料 · %1 × %2
Save the job as a file | Guardar el trabajo en un archivo | Auftrag als Datei speichern | Enregistrer le travail dans un fichier | 将任务保存为文件
Saved %1 min ago | Guardado hace %1 min | Vor %1 Min. gespeichert | Enregistré il y a %1 min | %1 分钟前已保存
Saved %1. | Guardado %1. | %1 gespeichert. | %1 enregistré. | 已保存 %1。
Saved in this browser | Guardado en este navegador | In diesem Browser gespeichert | Enregistré dans ce navigateur | 已保存在此浏览器
Send to the machine | Enviar a la máquina | An die Maschine senden | Envoyer à la machine | 发送到机床
Settings | Ajustes | Einstellungen | Réglages | 设置
Shape | Forma | Form | Forme | 形状
Sheet | Chapa | Tafel | Tôle | 板材
Sheet %1 | Chapa %1 | Tafel %1 | Tôle %1 | 板材 %1
Sheet %1 as DXF | Chapa %1 en DXF | Tafel %1 als DXF | Tôle %1 en DXF | 板材 %1 导出 DXF
Sheet %1 as SVG | Chapa %1 en SVG | Tafel %1 als SVG | Tôle %1 en SVG | 板材 %1 导出 SVG
Sheet %1 · DXF | Chapa %1 · DXF | Tafel %1 · DXF | Tôle %1 · DXF | 板材 %1 · DXF
Sheets | Chapas | Tafeln | Tôles | 板材数
Show the cutting order on the sheet | Ver el orden de corte en la chapa | Schneidreihenfolge auf der Tafel zeigen | Afficher l'ordre de coupe sur la tôle | 在板材上显示切割顺序
Size | Tamaño | Größe | Taille | 尺寸
Source code and help | Código fuente y ayuda | Quellcode und Hilfe | Code source et aide | 源代码与帮助
Stainless AISI 304 | Inoxidable AISI 304 | Edelstahl AISI 304 | Inox AISI 304 | 不锈钢 AISI 304
Stainless AISI 316 | Inoxidable AISI 316 | Edelstahl AISI 316 | Inox AISI 316 | 不锈钢 AISI 316
Start a new job? The parts and the layout of this one are cleared. | ¿Empezar un trabajo nuevo? Se borran las piezas y el anidado de este. | Neuen Auftrag beginnen? Teile und Schachtelung dieses Auftrags werden gelöscht. | Commencer un nouveau travail ? Les pièces et l'imbrication de celui-ci sont effacées. | 开始新任务？当前任务的零件和排样将被清除。
Starting the engine… | Arrancando el motor… | Engine wird gestartet… | Démarrage du moteur… | 正在启动引擎…
Steel S235 | Acero S235 | Stahl S235 | Acier S235 | 钢 S235
Steel S355 | Acero S355 | Stahl S355 | Acier S355 | 钢 S355
Steps of the job | Pasos del trabajo | Schritte des Auftrags | Étapes du travail | 任务步骤
Stop | Parar | Stopp | Arrêter | 停止
Support Nestalis | Apoyar a Nestalis | Nestalis unterstützen | Soutenir Nestalis | 支持 Nestalis
The first lines of the program | Las primeras líneas del programa | Die ersten Zeilen des Programms | Les premières lignes du programme | 程序的前几行
The job (to open it again) | El trabajo (para volver a abrirlo) | Der Auftrag (zum erneuten Öffnen) | Le travail (pour le rouvrir) | 任务文件（以便再次打开）
The nested sheet | La chapa anidada | Die geschachtelte Tafel | La tôle imbriquée | 排样后的板材
The nesting failed: %1 | El anidado ha fallado: %1 | Die Schachtelung ist fehlgeschlagen: %1 | L'imbrication a échoué : %1 | 排样失败：%1
The parts or the sheet changed: nest again to update. | Las piezas o la chapa han cambiado: anida otra vez para actualizar. | Teile oder Tafel haben sich geändert: erneut schachteln. | Les pièces ou la tôle ont changé : imbriquez à nouveau. | 零件或板材已更改：请重新排样。
Thickness | Espesor | Dicke | Épaisseur | 厚度
Travel | Desplazamiento | Leerweg | Déplacement | 空程
Travel speed | Velocidad en vacío | Eilganggeschwindigkeit | Vitesse à vide | 空程速度
Try the example | Probar el ejemplo | Beispiel ausprobieren | Essayer l'exemple | 试试示例
Turn the parts | Giros | Drehen | Rotations | 旋转
Untitled job | Trabajo sin nombre | Unbenannter Auftrag | Travail sans nom | 未命名任务
Uses one core of this device | Usa un núcleo de este equipo | Nutzt einen Kern dieses Geräts | Utilise un cœur de cet appareil | 使用本设备的 1 个核心
Uses the %1 cores of this device | Usa los %1 núcleos de este equipo | Nutzt die %1 Kerne dieses Geräts | Utilise les %1 cœurs de cet appareil | 使用本设备的 %1 个核心
Washer Ø%1 / Ø%2 | Arandela Ø%1 / Ø%2 | Scheibe Ø%1 / Ø%2 | Rondelle Ø%1 / Ø%2 | 垫圈 Ø%1 / Ø%2
Width | Ancho | Breite | Largeur | 宽度
Zoom in | Acercar | Vergrößern | Zoomer | 放大
Zoom out | Alejar | Verkleinern | Dézoomer | 缩小
sheet | chapa | tafel | tole | 板材
`;

const order: Lang[] = ['en', 'es', 'de', 'fr', 'zh'];
const dicts: Record<string, Record<string, string>> = {};
for (const line of TABLE.split('\n')) {
  if (!line.trim()) continue;
  const cols = line.split(' | ');
  for (let i = 1; i < order.length; i++) {
    if (cols[i]?.trim()) (dicts[order[i]] ??= {})[cols[0]] = cols[i].trim();
  }
}
// The postprocessors' names and descriptions, as the desktop program says them (scripts/post-words.py).
for (const l of order.slice(1)) addWords(l, { ...((postWords as Record<string, Record<string, string>>)[l] ?? {}), ...(dicts[l] ?? {}) });
