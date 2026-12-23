// The interface's words in every language: English | Español | Deutsch | Français | 中文.
// One line per text, the columns separated by " | ". A missing column stays in English.
import { addWords, lang, type Lang } from './i18n';
import { commentWords } from './state';
import postWords from './postwords.json';

const TABLE = `
%1 % | %1 % | %1 % | %1 % | %1%
%1 (copy) | %1 (copia) | %1 (Kopie) | %1 (copie) | %1（副本）
%1 cm² | %1 cm² | %1 cm² | %1 cm² | %1 平方厘米
%1 copies added. | %1 copias añadidas. | %1 Kopien hinzugefügt. | %1 copies ajoutées. | 已添加 %1 个副本。
%1 h %2 min | %1 h %2 min | %1 h %2 min | %1 h %2 min | %1 小时 %2 分
%1 holes | %1 taladros | %1 Löcher | %1 trous | %1 个孔
%1 is not a Nestalis project. | %1 no es un trabajo de Nestalis. | %1 ist kein Nestalis-Auftrag. | %1 n'est pas un travail Nestalis. | %1 不是 Nestalis 任务。
%1 kg | %1 kg | %1 kg | %1 kg | %1 千克
%1 kinds | %1 tipos | %1 Sorten | %1 types | %1 种
%1 m | %1 m | %1 m | %1 m | %1 米
%1 min | %1 min | %1 min | %1 min | %1 分钟
%1 mm | %1 mm | %1 mm | %1 mm | %1 毫米
%1 parts | %1 piezas | %1 Teile | %1 pièces | %1 个零件
%1 parts added. | %1 piezas añadidas. | %1 Teile hinzugefügt. | %1 pièces ajoutées. | 已添加 %1 个零件。
%1 parts do not fit | %1 piezas no caben | %1 Teile passen nicht | %1 pièces ne rentrent pas | %1 个零件放不下
%1 parts do not fit on the sheet and are not in this quote. | %1 piezas no caben en la chapa y no están en este presupuesto. | %1 Teile passen nicht auf die Tafel und sind nicht in diesem Angebot. | %1 pièces ne rentrent pas dans la tôle et ne sont pas dans ce devis. | %1 个零件放不进板材，未计入此报价。
%1 parts do not fit on the sheet. | %1 piezas no caben en la chapa. | %1 Teile passen nicht auf die Tafel. | %1 pièces ne rentrent pas dans la tôle. | %1 个零件放不进板材。
%1 parts on sheets of %2 × %3 mm. | %1 piezas en chapas de %2 × %3 mm. | %1 Teile auf Tafeln von %2 × %3 mm. | %1 pièces sur des tôles de %2 × %3 mm. | %1 个零件，板材 %2 × %3 毫米。
%1 pierces | %1 perforaciones | %1 Einstiche | %1 perçages | %1 次穿孔
%1 s | %1 s | %1 s | %1 s | %1 秒
%1 € | %1 € | %1 € | %1 € | %1 €
1 copy added. | 1 copia añadida. | 1 Kopie hinzugefügt. | 1 copie ajoutée. | 已添加 1 个副本。
1 hole | 1 taladro | 1 Loch | 1 trou | 1 个孔
1 kind | 1 tipo | 1 Sorte | 1 type | 1 种
1 part | 1 pieza | 1 Teil | 1 pièce | 1 个零件
1 part added. | 1 pieza añadida. | 1 Teil hinzugefügt. | 1 pièce ajoutée. | 已添加 1 个零件。
1 part does not fit | 1 pieza no cabe | 1 Teil passt nicht | 1 pièce ne rentre pas | 1 个零件放不下
1 part does not fit on the sheet. | 1 pieza no cabe en la chapa. | 1 Teil passt nicht auf die Tafel. | 1 pièce ne rentre pas dans la tôle. | 1 个零件放不进板材。
A new sheet | Una chapa nueva | Eine neue Tafel | Une nouvelle tôle | 新板材
Add | Añadir | Hinzufügen | Ajouter | 添加
Add drawings | Añadir dibujos | Zeichnungen hinzufügen | Ajouter des dessins | 添加图纸
Add drawings or open a job… | Añadir dibujos o abrir un trabajo… | Zeichnungen hinzufügen oder Auftrag öffnen… | Ajouter des dessins ou ouvrir un travail… | 添加图纸或打开任务…
Add DXF or SVG drawings, or drop them here. Everything stays on your device. | Añade dibujos DXF o SVG, o suéltalos aquí. Todo se queda en tu equipo. | Füge DXF- oder SVG-Zeichnungen hinzu oder lege sie hier ab. Alles bleibt auf deinem Gerät. | Ajoutez des dessins DXF ou SVG, ou déposez-les ici. Tout reste sur votre appareil. | 添加 DXF 或 SVG 图纸，或拖放到这里。所有数据都留在你的设备上。
Add some parts first. | Primero añade alguna pieza. | Füge zuerst Teile hinzu. | Ajoutez d'abord des pièces. | 请先添加零件。
Aluminium 1050 | Aluminio 1050 | Aluminium 1050 | Aluminium 1050 | 铝 1050
Aluminium AlMg3 | Aluminio AlMg3 | Aluminium AlMg3 | Aluminium AlMg3 | 铝 AlMg3
Amount | Importe | Betrag | Montant | 金额
Area | Área | Fläche | Surface | 面积
As the nesting | Como el anidado | Wie die Schachtelung | Comme l'imbrication | 同排样设置
Brass | Latón | Messing | Laiton | 黄铜
Cancel | Cancelar | Abbrechen | Annuler | 取消
Changes not nested yet | Cambios sin anidar | Änderungen noch nicht geschachtelt | Modifications pas encore imbriquées | 有未排样的更改
Charge only the length used of the last sheet | Cobrar solo el largo usado de la última chapa | Von der letzten Tafel nur die genutzte Länge berechnen | Ne facturer que la longueur utilisée de la dernière tôle | 最后一张板材只按使用长度计费
Checked | Revisado | Geprüft | Vérifié | 已检查
Classic version (the desktop program in the browser) | Versión clásica (el programa de escritorio en el navegador) | Klassische Version (das Desktop-Programm im Browser) | Version classique (le programme de bureau dans le navigateur) | 经典版（浏览器中的桌面程序）
Close | Cerrar | Schließen | Fermer | 关闭
Close (Esc) | Cerrar (Esc) | Schließen (Esc) | Fermer (Échap) | 关闭 (Esc)
Cold-rolled steel DC01 | Acero laminado en frío DC01 | Kaltband DC01 | Acier laminé à froid DC01 | 冷轧钢 DC01
Common-line cutting (parts one kerf apart) | Corte en línea común (piezas a una sangría) | Gemeinsamer Schnitt (Teile eine Schnittfuge auseinander) | Coupe en ligne commune (pièces à une saignée) | 共边切割（零件间距为一个割缝）
Contour %1 of %2 | Contorno %1 de %2 | Kontur %1 von %2 | Contour %1 sur %2 | 轮廓 %1 / %2
Control (postprocessor) | Control (postprocesador) | Steuerung (Postprozessor) | Commande (post-processeur) | 控制系统（后处理器）
Copies | Cantidad | Anzahl | Quantité | 数量
Copies of %1 | Cantidad de %1 | Anzahl von %1 | Quantité de %1 | %1 的数量
Copper | Cobre | Kupfer | Cuivre | 铜
Copy | Copia | Kopie | Copie | 复制
Cost | Coste | Kosten | Coût | 成本
Custom | Personalizado | Benutzerdefiniert | Personnalisé | 自定义
Customer | Cliente | Kunde | Client | 客户
Cut | Corte | Schnitt | Coupe | 切割
Cut by | Cortado por | Geschnitten von | Coupé par | 切割人
Cut length | Longitud de corte | Schnittlänge | Longueur de coupe | 切割长度
Cutting | Corte | Schneiden | Découpe | 切割
Cutting order | Orden de corte | Schneidreihenfolge | Ordre de coupe | 切割顺序
Cutting settings | Ajustes de corte | Schneideinstellungen | Réglages de coupe | 切割设置
Cutting speed | Velocidad de corte | Schnittgeschwindigkeit | Vitesse de coupe | 切割速度
Cutting time | Tiempo de corte | Schneidzeit | Temps de coupe | 切割时间
Date | Fecha | Datum | Date | 日期
Density | Densidad | Dichte | Densité | 密度
Diameter | Diámetro | Durchmesser | Diamètre | 直径
Disc | Disco | Scheibe | Disque | 圆片
Disc Ø%1 | Disco Ø%1 | Scheibe Ø%1 | Disque Ø%1 | 圆片 Ø%1
Documents | Documentos | Dokumente | Documents | 文档
Download the program | Descargar el programa | Programm herunterladen | Télécharger le programme | 下载程序
Drag a part to move it; click it to turn, copy or remove it. | Arrastra una pieza para moverla; haz clic para girarla, copiarla o quitarla. | Ziehe ein Teil, um es zu verschieben; klicke darauf, um es zu drehen, zu kopieren oder zu entfernen. | Faites glisser une pièce pour la déplacer ; cliquez pour la tourner, la copier ou la retirer. | 拖动零件可移动；点击可旋转、复制或移除。
Drawings | Dibujos | Zeichnungen | Dessins | 图纸
Drop DXF or SVG drawings here, or add them from your device. | Suelta aquí dibujos DXF o SVG, o añádelos desde tu equipo. | Lege DXF- oder SVG-Zeichnungen hier ab oder füge sie von deinem Gerät hinzu. | Déposez ici des dessins DXF ou SVG, ou ajoutez-les depuis votre appareil. | 把 DXF 或 SVG 图纸拖到这里，或从设备中添加。
Drop the DXF or SVG drawings to add them | Suelta los dibujos DXF o SVG para añadirlos | Lege die DXF- oder SVG-Zeichnungen ab, um sie hinzuzufügen | Déposez les dessins DXF ou SVG pour les ajouter | 松开即可添加 DXF 或 SVG 图纸
Duplicate | Duplicar | Duplizieren | Dupliquer | 复制零件
Edge margin | Margen al borde | Randabstand | Marge au bord | 边距
Engine: %1 cores | Motor: %1 núcleos | Engine: %1 Kerne | Moteur : %1 cœurs | 引擎：%1 核
Engine: one core | Motor: un núcleo | Engine: ein Kern | Moteur : un cœur | 引擎：单核
Enter on straight edges, never on corners | Entrar por tramos rectos, nunca por esquinas | An geraden Kanten einstechen, nie an Ecken | Entrer sur les bords droits, jamais dans les coins | 从直边切入，不在拐角切入
Every part fits | Todas las piezas caben | Alle Teile passen | Toutes les pièces rentrent | 所有零件都放得下
Every sheet as DXF | Todas las chapas en DXF | Alle Tafeln als DXF | Toutes les tôles en DXF | 所有板材导出 DXF
Example: brackets and flanges | Ejemplo: soportes y bridas | Beispiel: Halter und Flansche | Exemple : supports et brides | 示例：支架和法兰
Export | Exportar | Exportieren | Exporter | 导出
Fill | Llenar | Füllen | Remplir | 填充
Fill the room left with this part | Llenar el hueco que queda con esta pieza | Den freien Platz mit diesem Teil füllen | Remplir la place libre avec cette pièce | 用此零件填满剩余空间
Filler: only in the room left over | Relleno: solo en el hueco que sobre | Füllteil: nur im übrigen Platz | Remplissage : seulement dans la place restante | 填充件：只放在剩余空间
Find a part | Buscar pieza | Teil suchen | Chercher une pièce | 查找零件
Fit | Ajustar | Einpassen | Ajuster | 适应
Fit the sheet to the screen | Ajustar la chapa a la pantalla | Tafel an den Bildschirm anpassen | Ajuster la tôle à l'écran | 板材适应屏幕
For | Para | Für | Pour | 致
Free software (MIT licence) | Software libre (licencia MIT) | Freie Software (MIT-Lizenz) | Logiciel libre (licence MIT) | 自由软件（MIT 许可证）
Gap between parts | Separación entre piezas | Abstand zwischen Teilen | Écart entre pièces | 零件间距
Height | Alto | Höhe | Hauteur | 高度
Hole Ø | Agujero Ø | Loch Ø | Trou Ø | 孔 Ø
In columns, left to right | En columnas, de izquierda a derecha | In Spalten, von links nach rechts | En colonnes, de gauche à droite | 按列，从左到右
Kerf | Sangría | Schnittfuge | Saignée | 割缝
kg each | kg unidad | kg je Stück | kg l'unité | 单件千克
Language | Idioma | Sprache | Langue | 语言
Lead-in | Entrada | Anfahrweg | Amorce | 引入线
Lead-in as an arc | Entrada en arco | Anfahrt als Bogen | Amorce en arc | 圆弧引入
Lead-out | Salida | Abfahrweg | Sortie | 引出线
Load the example | Cargar el ejemplo | Beispiel laden | Charger l'exemple | 加载示例
Look for a better one | Buscar uno mejor | Nach einem besseren suchen | Chercher mieux | 继续优化
Looking for a better one · %1 · %2 | Buscando uno mejor · %1 · %2 | Suche nach einem besseren · %1 · %2 | Recherche d'une meilleure · %1 · %2 | 正在优化 · %1 · %2
Machine | Máquina | Maschine | Machine | 机床
Machine cost | Coste de máquina | Maschinenkosten | Coût machine | 机床成本
Machine: %1 | Máquina: %1 | Maschine: %1 | Machine : %1 | 机床：%1
Machine: %1 at %2/h | Máquina: %1 a %2/h | Maschine: %1 zu %2/h | Machine : %1 à %2/h | 机床：%1，%2/小时
Margin | Margen | Marge | Marge | 利润
Margin %1 % | Margen %1 % | Marge %1 % | Marge %1 % | 利润 %1%
Mark holes under | Marcar agujeros menores de | Löcher kleiner als markieren | Marquer les trous de moins de | 小于此尺寸的孔只打标
Material | Material | Material | Matière | 材料
Material price | Precio del material | Materialpreis | Prix de la matière | 材料价格
Material used | Aprovechamiento | Materialausnutzung | Utilisation | 材料利用率
Material: %1 kg | Material: %1 kg | Material: %1 kg | Matière : %1 kg | 材料：%1 千克
Material: %1 kg at %2/kg | Material: %1 kg a %2/kg | Material: %1 kg zu %2/kg | Matière : %1 kg à %2/kg | 材料：%1 千克，%2/千克
Micro-joint length | Largo del microunión | Länge der Mikroverbindung | Longueur de la micro-attache | 微连接长度
Micro-joints per part | Microuniones por pieza | Mikroverbindungen je Teil | Micro-attaches par pièce | 每个零件的微连接
Mirror | Espejo | Spiegeln | Miroir | 镜像
More | Más | Mehr | Plus | 更多
More cutting settings | Más ajustes de corte | Weitere Schneideinstellungen | Plus de réglages de coupe | 更多切割设置
Nearest next (least travel) | La más cercana (menos recorrido) | Nächste zuerst (wenig Leerweg) | La plus proche (moins de déplacement) | 最近优先（空程最少）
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
One more copy | Una copia más | Eine Kopie mehr | Une copie de plus | 再加一个
One more: %1 | Una más: %1 | Eins mehr: %1 | Une de plus : %1 | 增加一个：%1
Only DXF and SVG drawings can be added. | Solo se pueden añadir dibujos DXF y SVG. | Nur DXF- und SVG-Zeichnungen können hinzugefügt werden. | Seuls les dessins DXF et SVG peuvent être ajoutés. | 只能添加 DXF 和 SVG 图纸。
Opened %1. | Abierto %1. | %1 geöffnet. | %1 ouvert. | 已打开 %1。
Overcut | Sobrecorte | Überschnitt | Surcoupe | 过切
Part | Pieza | Teil | Pièce | 零件
Parts | Piezas | Teile | Pièces | 零件
Pause | Pausa | Pause | Pause | 暂停
Pierce time | Tiempo de perforación | Einstechzeit | Temps de perçage | 穿孔时间
Pierces | Perforaciones | Einstiche | Perçages | 穿孔次数
Placing the parts · %1 of %2 | Colocando las piezas · %1 de %2 | Teile werden platziert · %1 von %2 | Placement des pièces · %1 sur %2 | 正在放置零件 · %1 / %2
Play | Reproducir | Abspielen | Lecture | 播放
Price each | Precio unidad | Stückpreis | Prix unitaire | 单价
Program | Programa | Programm | Programme | 程序
Quote | Presupuesto | Angebot | Devis | 报价
Ready to nest | Listo para anidar | Bereit zum Schachteln | Prêt à imbriquer | 可以排样了
Rectangle | Rectángulo | Rechteck | Rectangle | 矩形
Rectangle %1 × %2 | Rectángulo %1 × %2 | Rechteck %1 × %2 | Rectangle %1 × %2 | 矩形 %1 × %2
Rectangle or disc | Rectángulo o disco | Rechteck oder Scheibe | Rectangle ou disque | 矩形或圆片
Redo | Rehacer | Wiederholen | Rétablir | 重做
Redo (Ctrl+Y) | Rehacer (Ctrl+Y) | Wiederholen (Strg+Y) | Rétablir (Ctrl+Y) | 重做 (Ctrl+Y)
Remove | Quitar | Entfernen | Retirer | 移除
Remove from the sheet | Quitar de la chapa | Von der Tafel entfernen | Retirer de la tôle | 从板材移除
Remove from the sheet (Del) | Quitar de la chapa (Supr) | Von der Tafel entfernen (Entf) | Retirer de la tôle (Suppr) | 从板材移除 (Del)
Rename | Cambiar nombre | Umbenennen | Renommer | 重命名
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
sheet | chapa | tafel | tole | 板材
Sheet %1 | Chapa %1 | Tafel %1 | Tôle %1 | 板材 %1
Sheet %1 as DXF | Chapa %1 en DXF | Tafel %1 als DXF | Tôle %1 en DXF | 板材 %1 导出 DXF
Sheet %1 as SVG | Chapa %1 en SVG | Tafel %1 als SVG | Tôle %1 en SVG | 板材 %1 导出 SVG
Sheet %1 · DXF | Chapa %1 · DXF | Tafel %1 · DXF | Tôle %1 · DXF | 板材 %1 · DXF
Sheet change | Cambio de chapa | Tafelwechsel | Changement de tôle | 换板时间
Sheets | Chapas | Tafeln | Tôles | 板材数
Shop sheet | Hoja de taller | Werkstattblatt | Fiche d'atelier | 车间单
Show the cutting order on the sheet | Ver el orden de corte en la chapa | Schneidreihenfolge auf der Tafel zeigen | Afficher l'ordre de coupe sur la tôle | 在板材上显示切割顺序
Simulation of the cutting | Simulación del corte | Simulation des Schneidens | Simulation de la coupe | 切割模拟
Size | Tamaño | Größe | Taille | 尺寸
Source code and help | Código fuente y ayuda | Quellcode und Hilfe | Code source et aide | 源代码与帮助
Speed | Velocidad | Geschwindigkeit | Vitesse | 速度
Spread the heat | Repartir el calor | Wärme verteilen | Répartir la chaleur | 分散热量
Stainless AISI 304 | Inoxidable AISI 304 | Edelstahl AISI 304 | Inox AISI 304 | 不锈钢 AISI 304
Stainless AISI 316 | Inoxidable AISI 316 | Edelstahl AISI 316 | Inox AISI 316 | 不锈钢 AISI 316
Start a new job? The parts and the layout of this one are cleared. | ¿Empezar un trabajo nuevo? Se borran las piezas y el anidado de este. | Neuen Auftrag beginnen? Teile und Schachtelung dieses Auftrags werden gelöscht. | Commencer un nouveau travail ? Les pièces et l'imbrication de celui-ci sont effacées. | 开始新任务？当前任务的零件和排样将被清除。
Starting the engine… | Arrancando el motor… | Engine wird gestartet… | Démarrage du moteur… | 正在启动引擎…
Steel S235 | Acero S235 | Stahl S235 | Acier S235 | 钢 S235
Steel S355 | Acero S355 | Stahl S355 | Acier S355 | 钢 S355
Steps of the job | Pasos del trabajo | Schritte des Auftrags | Étapes du travail | 任务步骤
Stop | Parar | Stopp | Arrêter | 停止
Support Nestalis | Apoyar a Nestalis | Nestalis unterstützen | Soutenir Nestalis | 支持 Nestalis
Take it to another sheet | Llevarla a otra chapa | Auf eine andere Tafel bringen | L'amener sur une autre tôle | 移到另一张板材
Tap a part to move, turn or copy it. | Toca una pieza para moverla, girarla o copiarla. | Tippe auf ein Teil, um es zu verschieben, zu drehen oder zu kopieren. | Touchez une pièce pour la déplacer, la tourner ou la copier. | 点按零件可移动、旋转或复制。
That could not be done: %1 | No se ha podido hacer: %1 | Das ging nicht: %1 | Impossible : %1 | 无法完成：%1
The chosen part: %1 | La pieza elegida: %1 | Das gewählte Teil: %1 | La pièce choisie : %1 | 选中的零件：%1
The first lines of the program | Las primeras líneas del programa | Die ersten Zeilen des Programms | Les premières lignes du programme | 程序的前几行
The job (to open it again) | El trabajo (para volver a abrirlo) | Der Auftrag (zum erneuten Öffnen) | Le travail (pour le rouvrir) | 任务文件（以便再次打开）
The nested sheet | La chapa anidada | Die geschachtelte Tafel | La tôle imbriquée | 排样后的板材
The nesting failed: %1 | El anidado ha fallado: %1 | Die Schachtelung ist fehlgeschlagen: %1 | L'imbrication a échoué : %1 | 排样失败：%1
The parts or the sheet changed: nest again to update. | Las piezas o la chapa han cambiado: anida otra vez para actualizar. | Teile oder Tafel haben sich geändert: erneut schachteln. | Les pièces ou la tôle ont changé : imbriquez à nouveau. | 零件或板材已更改：请重新排样。
There is no room for another one. | No cabe otra. | Kein Platz für ein weiteres. | Il n'y a pas de place pour une autre. | 放不下更多了。
There is no room for it there. | No cabe ahí. | Dort ist kein Platz dafür. | Elle ne rentre pas là. | 那里放不下。
They open in the print window: print them or save them as PDF. | Se abren en la ventana de imprimir: imprímelos o guárdalos como PDF. | Sie öffnen sich im Druckfenster: drucken oder als PDF speichern. | Ils s'ouvrent dans la fenêtre d'impression : imprimez-les ou enregistrez-les en PDF. | 在打印窗口中打开：可打印或另存为 PDF。
Thickness | Espesor | Dicke | Épaisseur | 厚度
This part may not be turned. | Esta pieza no se puede girar. | Dieses Teil darf nicht gedreht werden. | Cette pièce ne peut pas être tournée. | 此零件不允许旋转。
Time | Tiempo | Zeit | Temps | 时间
Total (taxes not included) | Total (impuestos no incluidos) | Gesamt (ohne Steuern) | Total (hors taxes) | 合计（不含税）
Travel | Desplazamiento | Leerweg | Déplacement | 空程
Travel speed | Velocidad en vacío | Eilganggeschwindigkeit | Vitesse à vide | 空程速度
Try the example | Probar el ejemplo | Beispiel ausprobieren | Essayer l'exemple | 试试示例
Turn | Girar | Drehen | Tourner | 旋转
Turn (R) | Girar (R) | Drehen (R) | Tourner (R) | 旋转 (R)
Turn the parts | Giros | Drehen | Rotations | 旋转
Turn this part | Giros de esta pieza | Drehen dieses Teils | Rotations de cette pièce | 此零件的旋转
Undo | Deshacer | Rückgängig | Annuler | 撤销
Undo (Ctrl+Z) | Deshacer (Ctrl+Z) | Rückgängig (Strg+Z) | Annuler (Ctrl+Z) | 撤销 (Ctrl+Z)
Untitled job | Trabajo sin nombre | Unbenannter Auftrag | Travail sans nom | 未命名任务
Urgent: on the first sheets | Urgente: en las primeras chapas | Dringend: auf den ersten Tafeln | Urgente : sur les premières tôles | 加急：放在前几张板材
Uses one core of this device | Usa un núcleo de este equipo | Nutzt einen Kern dieses Geräts | Utilise un cœur de cet appareil | 使用本设备的 1 个核心
Uses the %1 cores of this device | Usa los %1 núcleos de este equipo | Nutzt die %1 Kerne dieses Geräts | Utilise les %1 cœurs de cet appareil | 使用本设备的 %1 个核心
Washer Ø%1 / Ø%2 | Arandela Ø%1 / Ø%2 | Scheibe Ø%1 / Ø%2 | Rondelle Ø%1 / Ø%2 | 垫圈 Ø%1 / Ø%2
Weight | Peso | Gewicht | Poids | 重量
Width | Ancho | Breite | Largeur | 宽度
Working… | Trabajando… | Wird bearbeitet… | En cours… | 处理中…
Zoom in | Acercar | Vergrößern | Zoomer | 放大
Zoom out | Alejar | Verkleinern | Dézoomer | 缩小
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

// The program's comments in the interface's language (those the desktop program has).
commentWords.current = () => (postWords as Record<string, Record<string, string>>)[lang.value] ?? {};
