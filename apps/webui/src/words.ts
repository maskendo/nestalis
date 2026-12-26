// The interface's words in every language: English | Español | Deutsch | Français | 中文.
// One line per text, the columns separated by " | ". A missing column stays in English.
import { addWords, lang, type Lang } from './i18n';
import { commentWords } from './state';
import postWords from './postwords.json';
import deskWords from './deskwords.json';

const TABLE = `
%1 % | %1 % | %1 % | %1 % | %1%
%1 (copy) | %1 (copia) | %1 (Kopie) | %1 (copie) | %1（副本）
%1 cm² | %1 cm² | %1 cm² | %1 cm² | %1 平方厘米
%1 copies added. | %1 copias añadidas. | %1 Kopien hinzugefügt. | %1 copies ajoutées. | 已添加 %1 个副本。
%1 fit on a sheet of %2 × %3. | Caben %1 en una chapa de %2 × %3. | %1 passen auf eine Tafel von %2 × %3. | Il en rentre %1 sur une tôle de %2 × %3. | %2 × %3 的板材可放 %1 个。
%1 flanges too short for the die (the shortest, %2 mm). | %1 alas demasiado cortas para la matriz (la más corta, %2 mm). | %1 Schenkel zu kurz für die Matrize (der kürzeste: %2 mm). | %1 ailes trop courtes pour la matrice (la plus courte : %2 mm). | %1 个翼边对模具来说太短（最短 %2 毫米）。
%1 h %2 min | %1 h %2 min | %1 h %2 min | %1 h %2 min | %1 小时 %2 分
%1 has no postprocessor. | %1 no tiene ningún postprocesador. | %1 enthält keinen Postprozessor. | %1 ne contient aucun post-processeur. | %1 中没有后处理器。
%1 holes | %1 taladros | %1 Löcher | %1 trous | %1 个孔
%1 holes are not inside the outline. | %1 agujeros no están dentro del contorno. | %1 Löcher liegen nicht in der Kontur. | %1 trous ne sont pas à l'intérieur du contour. | %1 个孔不在轮廓内。
%1 holes smaller than the thickness (the smallest, %2 mm): they may come out conical, or not at all. | %1 agujeros más pequeños que el espesor (el menor, %2 mm): pueden salir cónicos o no salir. | %1 Löcher kleiner als die Blechdicke (das kleinste: %2 mm): sie können konisch werden oder misslingen. | %1 trous plus petits que l'épaisseur (le plus petit : %2 mm) : ils peuvent sortir coniques, ou pas du tout. | %1 个孔小于板厚（最小 %2 毫米）：可能呈锥形或切不出来。
%1 holes too near a bend line (the nearest, %2 mm): the bend will pull them out of shape. | %1 agujeros demasiado cerca de un pliegue (el más próximo, a %2 mm): el pliegue los deformará. | %1 Löcher zu nah an einer Biegelinie (das nächste: %2 mm): die Biegung verzieht sie. | %1 trous trop près d'un pli (le plus proche : %2 mm) : le pli les déformera. | %1 个孔离折弯线太近（最近 %2 毫米）：折弯会使其变形。
%1 is in your library, for any other job. | %1 está en tu biblioteca, para cualquier otro trabajo. | %1 ist in deiner Bibliothek, für jeden anderen Auftrag. | %1 est dans votre bibliothèque, pour tout autre travail. | %1 已存入你的零件库，可用于其他任务。
%1 is not a Nestalis project. | %1 no es un trabajo de Nestalis. | %1 ist kein Nestalis-Auftrag. | %1 n'est pas un travail Nestalis. | %1 不是 Nestalis 任务。
%1 kg | %1 kg | %1 kg | %1 kg | %1 千克
%1 kinds | %1 tipos | %1 Sorten | %1 types | %1 种
%1 parts, %2 different | %1 piezas, %2 distintas | %1 Teile, %2 verschiedene | %1 pièces, %2 différentes | %1 个零件，%2 种
%1 m | %1 m | %1 m | %1 m | %1 米
%1 min | %1 min | %1 min | %1 min | %1 分钟
%1 mm | %1 mm | %1 mm | %1 mm | %1 毫米
%1 other holes | %1 agujeros más | %1 weitere Löcher | %1 autres trous | 另外 %1 个孔
%1 parts | %1 piezas | %1 Teile | %1 pièces | %1 个零件
%1 parts added. | %1 piezas añadidas. | %1 Teile hinzugefügt. | %1 pièces ajoutées. | 已添加 %1 个零件。
%1 parts do not fit | %1 piezas no caben | %1 Teile passen nicht | %1 pièces ne rentrent pas | %1 个零件放不下
%1 parts do not fit on the sheet and are not in this quote. | %1 piezas no caben en la chapa y no están en este presupuesto. | %1 Teile passen nicht auf die Tafel und sind nicht in diesem Angebot. | %1 pièces ne rentrent pas dans la tôle et ne sont pas dans ce devis. | %1 个零件放不进板材，未计入此报价。
%1 parts do not fit on the sheet. | %1 piezas no caben en la chapa. | %1 Teile passen nicht auf die Tafel. | %1 pièces ne rentrent pas dans la tôle. | %1 个零件放不进板材。
%1 parts have something to look at. | %1 piezas tienen algo que revisar. | Bei %1 Teilen gibt es etwas zu prüfen. | %1 pièces ont quelque chose à vérifier. | %1 个零件需要检查。
%1 parts on sheets of %2 × %3 mm. | %1 piezas en chapas de %2 × %3 mm. | %1 Teile auf Tafeln von %2 × %3 mm. | %1 pièces sur des tôles de %2 × %3 mm. | %1 个零件，板材 %2 × %3 毫米。
%1 pcs | %1 uds | %1 Stk. | %1 pcs | %1 件
%1 pierces | %1 perforaciones | %1 Einstiche | %1 perçages | %1 次穿孔
%1 places where the material is narrower than the thickness (%2 mm): between holes or near the edge. | %1 zonas donde el material es más estrecho que el espesor (%2 mm): entre agujeros o junto al borde. | %1 Stellen, an denen das Material schmaler als die Blechdicke ist (%2 mm): zwischen Löchern oder am Rand. | %1 endroits où la matière est plus étroite que l'épaisseur (%2 mm) : entre des trous ou près du bord. | %1 处材料窄于板厚（%2 毫米）：孔之间或靠近边缘。
%1 postprocessors added. | %1 postprocesadores añadidos. | %1 Postprozessoren hinzugefügt. | %1 post-processeurs ajoutés. | 已添加 %1 个后处理器。
%1 quantities updated. | %1 cantidades actualizadas. | %1 Mengen aktualisiert. | %1 quantités mises à jour. | 已更新 %1 个数量。
%1 s | %1 s | %1 s | %1 s | %1 秒
%1 sheets | %1 chapas | %1 Tafeln | %1 tôles | %1 张板材
%1 sheets and remnants, %2 m² | %1 chapas y retales, %2 m² | %1 Tafeln und Reste, %2 m² | %1 tôles et chutes, %2 m² | %1 张板材和余料，%2 平方米
%1 sheets taken from the stock. | %1 chapas descontadas del almacén. | %1 Tafeln vom Lager abgebucht. | %1 tôles retirées du stock. | 已从库存扣除 %1 张板材。
%1 zones, on every sheet of the job | %1 zonas, en todas las chapas del trabajo | %1 Zonen, auf jeder Tafel des Auftrags | %1 zones, sur toutes les tôles du travail | %1 个区域，适用于任务的每张板材
%1 € | %1 € | %1 € | %1 € | %1 €
1 copy added. | 1 copia añadida. | 1 Kopie hinzugefügt. | 1 copie ajoutée. | 已添加 1 个副本。
1 hole | 1 taladro | 1 Loch | 1 trou | 1 个孔
1 kind | 1 tipo | 1 Sorte | 1 type | 1 种
1 part | 1 pieza | 1 Teil | 1 pièce | 1 个零件
1 part added. | 1 pieza añadida. | 1 Teil hinzugefügt. | 1 pièce ajoutée. | 已添加 1 个零件。
1 part does not fit | 1 pieza no cabe | 1 Teil passt nicht | 1 pièce ne rentre pas | 1 个零件放不下
1 part does not fit on the sheet. | 1 pieza no cabe en la chapa. | 1 Teil passt nicht auf die Tafel. | 1 pièce ne rentre pas dans la tôle. | 1 个零件放不进板材。
1 postprocessor added. | 1 postprocesador añadido. | 1 Postprozessor hinzugefügt. | 1 post-processeur ajouté. | 已添加 1 个后处理器。
1 sheet | 1 chapa | 1 Tafel | 1 tôle | 1 张板材
1 zone, on every sheet of the job | 1 zona, en todas las chapas del trabajo | 1 Zone, auf jeder Tafel des Auftrags | 1 zone, sur toutes les tôles du travail | 1 个区域，适用于任务的每张板材
A font of yours (TTF, OTF)… | Una fuente tuya (TTF, OTF)… | Eine eigene Schrift (TTF, OTF)… | Une police à vous (TTF, OTF)… | 你自己的字体（TTF、OTF）…
A hole crosses itself. | Un agujero se cruza consigo mismo. | Ein Loch überschneidet sich selbst. | Un trou se croise lui-même. | 有一个孔自相交。
A hole with its measures | Un agujero con sus medidas | Ein Loch mit genauen Maßen | Un trou avec ses cotes | 按尺寸添加孔
A logo or a silhouette | Un logo o una silueta | Ein Logo oder eine Silhouette | Un logo ou une silhouette | 标志或剪影
A logo, a drawing or a photo with a plain background. What is dark becomes material. | Un logo, un dibujo o una foto con fondo liso. Lo oscuro será material. | Ein Logo, eine Zeichnung oder ein Foto mit einfarbigem Hintergrund. Dunkles wird Material. | Un logo, un dessin ou une photo sur fond uni. Ce qui est sombre devient matière. | 标志、图画或纯色背景的照片。深色部分成为材料。
A new sheet | Una chapa nueva | Eine neue Tafel | Une nouvelle tôle | 新板材
A picture | Una imagen | Ein Bild | Une image | 图片
A text | Un texto | Ein Text | Un texte | 文字
Adapt the program… | Adaptar el programa… | Programm anpassen… | Adapter le programme… | 调整程序格式…
Add | Añadir | Hinzufügen | Ajouter | 添加
Add a strip along an edge: | Añadir una franja en un borde: | Streifen an einer Kante: | Ajouter une bande sur un bord : | 沿边添加一条：
Add a thickness | Añadir un espesor | Dicke hinzufügen | Ajouter une épaisseur | 添加厚度
Add and go on | Añadir y seguir | Hinzufügen und weiter | Ajouter et continuer | 添加并继续
Add drawings | Añadir dibujos | Zeichnungen hinzufügen | Ajouter des dessins | 添加图纸
Add drawings or open a job | Añadir dibujos o abrir un trabajo | Zeichnungen hinzufügen oder Auftrag öffnen | Ajouter des dessins ou ouvrir un travail | 添加图纸或打开任务
Add drawings or open a job… | Añadir dibujos o abrir un trabajo… | Zeichnungen hinzufügen oder Auftrag öffnen… | Ajouter des dessins ou ouvrir un travail… | 添加图纸或打开任务…
Add DXF or SVG drawings, or drop them here. Everything stays on your device. | Añade dibujos DXF o SVG, o suéltalos aquí. Todo se queda en tu equipo. | Füge DXF- oder SVG-Zeichnungen hinzu oder lege sie hier ab. Alles bleibt auf deinem Gerät. | Ajoutez des dessins DXF ou SVG, ou déposez-les ici. Tout reste sur votre appareil. | 添加 DXF 或 SVG 图纸，或拖放到这里。所有数据都留在你的设备上。
Add some parts first. | Primero añade alguna pieza. | Füge zuerst Teile hinzu. | Ajoutez d'abord des pièces. | 请先添加零件。
All its corners | Todas sus esquinas | Alle Ecken | Tous ses coins | 所有角
All the shapes | Todas las formas | Alle Formen | Toutes les formes | 所有形状
Also cut and engrave | También cortar y grabar | Zusätzlich schneiden und gravieren | Aussi couper et graver | 附加切割与刻印
Aluminium 1050 | Aluminio 1050 | Aluminium 1050 | Aluminium 1050 | 铝 1050
Aluminium AlMg3 | Aluminio AlMg3 | Aluminium AlMg3 | Aluminium AlMg3 | 铝 AlMg3
Amount | Importe | Betrag | Montant | 金额
An outline with its measures | Un contorno con sus medidas | Eine Kontur mit genauen Maßen | Un contour avec ses cotes | 按尺寸创建轮廓
and close with | y terminan con | und enden mit | et se ferment avec | 注释结束符
Another picture | Otra imagen | Anderes Bild | Une autre image | 换一张图片
Arcs as G2 and G3 | Arcos con G2 y G3 | Bögen mit G2 und G3 | Arcs en G2 et G3 | 圆弧用 G2 和 G3
Area | Área | Fläche | Surface | 面积
Around | En círculo | Im Kreis | Autour | 环形
As for %1 mm:  | Como para %1 mm:  | Wie für %1 mm:  | Comme pour %1 mm :  | 按 %1 毫米： 
As the device | Como el equipo | Wie das Gerät | Comme l'appareil | 跟随设备
As the nesting | Como el anidado | Wie die Schachtelung | Comme l'imbrication | 同排样设置
At the pierce point | En el punto de perforación | Am Einstechpunkt | Au point de perçage | 在穿孔点
Before everything | Antes de todo | Ganz am Anfang | Avant tout | 最开始
Between %1 and %2 mm:  | Entre %1 y %2 mm:  | Zwischen %1 und %2 mm:  | Entre %1 et %2 mm :  | %1 至 %2 毫米之间： 
Between braces: {program}, {material}, {thickness}, {width}, {height}, {sheet}, {sheets}, {date}, {power}. | Entre llaves: {program}, {material}, {thickness}, {width}, {height}, {sheet}, {sheets}, {date}, {power}. | In Klammern: {program}, {material}, {thickness}, {width}, {height}, {sheet}, {sheets}, {date}, {power}. | Entre accolades : {program}, {material}, {thickness}, {width}, {height}, {sheet}, {sheets}, {date}, {power}. | 花括号内可用：{program}、{material}、{thickness}、{width}、{height}、{sheet}、{sheets}、{date}、{power}。
Border | Borde | Rand | Bordure | 边框
Bottom | Abajo | Unten | Bas | 下
Brass | Latón | Messing | Laiton | 黄铜
Built in | De serie | Mitgeliefert | Fournis | 内置
Cancel | Cancelar | Abbrechen | Annuler | 取消
Centre across | Centrar a lo ancho | Waagerecht mittig | Centrer en largeur | 水平居中
Centre down | Centrar a lo alto | Senkrecht mittig | Centrer en hauteur | 垂直居中
Centre from the left | Centro desde la izquierda | Mitte von links | Centre depuis la gauche | 中心距左边
Centre from the top | Centro desde arriba | Mitte von oben | Centre depuis le haut | 中心距上边
Change it | Cambiarlo | Ändern | Le modifier | 修改
Changes not nested yet | Cambios sin anidar | Änderungen noch nicht geschachtelt | Modifications pas encore imbriquées | 有未排样的更改
Charge only the length used of the last sheet | Cobrar solo el largo usado de la última chapa | Von der letzten Tafel nur die genutzte Länge berechnen | Ne facturer que la longueur utilisée de la dernière tôle | 最后一张板材只按使用长度计费
Checked | Revisado | Geprüft | Vérifié | 已检查
Checked: the program cuts the %1 contours of the job, where they are. | Comprobado: el programa corta los %1 contornos del trabajo, en su sitio. | Geprüft: Das Programm schneidet die %1 Konturen des Auftrags an ihrer Stelle. | Vérifié : le programme coupe les %1 contours du travail, à leur place. | 已检查：程序在正确位置切割任务的 %1 个轮廓。
Choose a picture | Elige una imagen | Bild wählen | Choisir une image | 选择图片
Choose the drawings together with the list. Not found: %1 | Elige los dibujos junto con la lista. No están: %1 | Wähle die Zeichnungen zusammen mit der Liste. Nicht gefunden: %1 | Choisissez les dessins en même temps que la liste. Introuvables : %1 | 请将图纸与清单一起选择。未找到：%1
Classic version (the desktop program in the browser) | Versión clásica (el programa de escritorio en el navegador) | Klassische Version (das Desktop-Programm im Browser) | Version classique (le programme de bureau dans le navigateur) | 经典版（浏览器中的桌面程序）
Click a line or a hole to change it. Double-click a side to add a point. | Haz clic en una línea o un agujero para cambiarlo. Doble clic en un lado para añadir un punto. | Klicke auf eine Linie oder ein Loch, um es zu ändern. Doppelklick auf eine Seite fügt einen Punkt hinzu. | Cliquez sur une ligne ou un trou pour le modifier. Double-clic sur un côté pour ajouter un point. | 点击线条或孔进行修改。双击边可添加点。
Click point by point; close on the first one or with Enter. Type a length for an exact side. | Haz clic punto a punto; cierra en el primero o con Intro. Teclea una longitud para un lado exacto. | Punkt für Punkt klicken; am ersten oder mit Enter schließen. Eine Länge tippen für eine genaue Seite. | Cliquez point par point ; fermez sur le premier ou avec Entrée. Tapez une longueur pour un côté exact. | 逐点点击；点击首点或按回车闭合。输入长度可得到精确边长。
Close | Cerrar | Schließen | Fermer | 关闭
Close (Esc) | Cerrar (Esc) | Schließen (Esc) | Fermer (Échap) | 关闭 (Esc)
Close without saving the changes? | ¿Cerrar sin guardar los cambios? | Schließen, ohne die Änderungen zu speichern? | Fermer sans enregistrer les modifications ? | 不保存更改就关闭？
Cold-rolled steel DC01 | Acero laminado en frío DC01 | Kaltband DC01 | Acier laminé à froid DC01 | 冷轧钢 DC01
Comments open with | Los comentarios empiezan con | Kommentare beginnen mit | Les commentaires s'ouvrent avec | 注释开始符
Common-line cutting (parts one kerf apart) | Corte en línea común (piezas a una sangría) | Gemeinsamer Schnitt (Teile eine Schnittfuge auseinander) | Coupe en ligne commune (pièces à une saignée) | 共边切割（零件间距为一个割缝）
Contour %1 of %2 | Contorno %1 de %2 | Kontur %1 von %2 | Contour %1 sur %2 | 轮廓 %1 / %2
Control (postprocessor) | Control (postprocesador) | Steuerung (Postprozessor) | Commande (post-processeur) | 控制系统（后处理器）
Copies | Cantidad | Anzahl | Quantité | 数量
Copies of %1 | Cantidad de %1 | Anzahl von %1 | Quantité de %1 | %1 的数量
Copper | Cobre | Kupfer | Cuivre | 铜
Copy | Copia | Kopie | Copie | 复制
Copy to change it | Copiar para cambiarlo | Kopieren und ändern | Copier pour modifier | 复制后修改
Corner | Esquina | Ecke | Coin | 角
Cost | Coste | Kosten | Coût | 成本
Costs (CSV, Excel) | Costes (CSV, Excel) | Kosten (CSV, Excel) | Coûts (CSV, Excel) | 成本（CSV、Excel）
Counting… | Contando… | Zähle… | Calcul… | 计算中…
Custom | Personalizado | Benutzerdefiniert | Personnalisé | 自定义
Customer | Cliente | Kunde | Client | 客户
Cut | Corte | Schnitt | Coupe | 切割
Cut by | Cortado por | Geschnitten von | Coupé par | 切割人
Cut length | Longitud de corte | Schnittlänge | Longueur de coupe | 切割长度
Cut the remnant free | Separar el retal con un corte | Rest abtrennen | Détacher la chute | 切下余料
Cut up the skeleton | Trocear el esqueleto | Restgitter zerteilen | Découper le squelette | 切碎骨架
Cutting | Corte | Schneiden | Découpe | 切割
Cutting depth, mm | Profundidad de corte, mm | Schnitttiefe, mm | Profondeur de coupe, mm | 切削深度，毫米
Cutting order | Orden de corte | Schneidreihenfolge | Ordre de coupe | 切割顺序
Cutting settings | Ajustes de corte | Schneideinstellungen | Réglages de coupe | 切割设置
Cutting speed | Velocidad de corte | Schnittgeschwindigkeit | Vitesse de coupe | 切割速度
Cutting time | Tiempo de corte | Schneidzeit | Temps de coupe | 切割时间
Dark look | Aspecto oscuro | Dunkles Aussehen | Aspect sombre | 深色外观
Date | Fecha | Datum | Date | 日期
Delete %1 | Borrar %1 | %1 löschen | Supprimer %1 | 删除 %1
Delete it? | ¿Borrarlo? | Löschen? | Le supprimer ? | 确定删除？
Density | Densidad | Dichte | Densité | 密度
Diameter | Diámetro | Durchmesser | Diamètre | 直径
Disc Ø%1 | Disco Ø%1 | Scheibe Ø%1 | Disque Ø%1 | 圆片 Ø%1
Documents | Documentos | Dokumente | Documents | 文档
Down | Abajo | Unten | Bas | 向下
Download the program | Descargar el programa | Programm herunterladen | Télécharger le programme | 下载程序
Drag a part to move it; click it to turn, copy or remove it. | Arrastra una pieza para moverla; haz clic para girarla, copiarla o quitarla. | Ziehe ein Teil, um es zu verschieben; klicke darauf, um es zu drehen, zu kopieren oder zu entfernen. | Faites glisser une pièce pour la déplacer ; cliquez pour la tourner, la copier ou la retirer. | 拖动零件可移动；点击可旋转、复制或移除。
Drag between two points: it catches corners and centres. | Arrastra entre dos puntos: se pega a esquinas y centros. | Zwischen zwei Punkten ziehen: Ecken und Mitten werden gefangen. | Glissez entre deux points : les coins et centres sont accrochés. | 在两点间拖动：自动吸附角点和中心。
Drag from edge to edge, where the sheet folds. | Arrastra de borde a borde, por donde se pliega. | Von Kante zu Kante ziehen, wo das Blech gebogen wird. | Glissez d'un bord à l'autre, là où la tôle se plie. | 在折弯处从一边拖到另一边。
Drag to draw a hole. | Arrastra para dibujar un agujero. | Ziehen, um ein Loch zu zeichnen. | Glissez pour dessiner un trou. | 拖动以绘制孔。
Drag to draw the outline of the part. | Arrastra para dibujar el contorno de la pieza. | Ziehen, um die Kontur des Teils zu zeichnen. | Glissez pour dessiner le contour de la pièce. | 拖动以绘制零件轮廓。
Draw a part | Dibujar una pieza | Teil zeichnen | Dessiner une pièce | 绘制零件
Draw the outline of the part. | Dibuja el contorno de la pieza. | Zeichne die Kontur des Teils. | Dessinez le contour de la pièce. | 请绘制零件轮廓。
Drawing tools | Herramientas de dibujo | Zeichenwerkzeuge | Outils de dessin | 绘图工具
Drawings | Dibujos | Zeichnungen | Dessins | 图纸
Drawings from my device | Dibujos de mi equipo | Zeichnungen von meinem Gerät | Dessins de mon appareil | 设备中的图纸
Drawings of the parts (PDF) | Planos de las piezas (PDF) | Zeichnungen der Teile (PDF) | Plans des pièces (PDF) | 零件图（PDF）
Drop DXF or SVG drawings here, or add them from your device. | Suelta aquí dibujos DXF o SVG, o añádelos desde tu equipo. | Lege DXF- oder SVG-Zeichnungen hier ab oder füge sie von deinem Gerät hinzu. | Déposez ici des dessins DXF ou SVG, ou ajoutez-les depuis votre appareil. | 把 DXF 或 SVG 图纸拖到这里，或从设备中添加。
Drop the DXF or SVG drawings to add them | Suelta los dibujos DXF o SVG para añadirlos | Lege die DXF- oder SVG-Zeichnungen ab, um sie hinzuzufügen | Déposez les dessins DXF ou SVG pour les ajouter | 松开即可添加 DXF 或 SVG 图纸
Duplicate | Duplicar | Duplizieren | Dupliquer | 复制零件
DXF, SVG or a parts list (CSV) | DXF, SVG o una lista de piezas (CSV) | DXF, SVG oder eine Teileliste (CSV) | DXF, SVG ou une liste de pièces (CSV) | DXF、SVG 或零件清单（CSV）
Each contour | Cada contorno | Jede Kontur | Chaque contour | 每个轮廓
Each move from the last one (G91) | Cada movimiento desde el anterior (G91) | Jede Bewegung ab der letzten (G91) | Chaque mouvement depuis le précédent (G91) | 每次移动相对上一点（G91）
Edge margin | Margen al borde | Randabstand | Marge au bord | 边距
Edit the chosen part | Editar la pieza elegida | Gewähltes Teil bearbeiten | Modifier la pièce choisie | 编辑选中的零件
Edit the part | Editar la pieza | Teil bearbeiten | Modifier la pièce | 编辑零件
End of the program | Fin del programa | Programmende | Fin du programme | 程序结束
Engine: %1 cores | Motor: %1 núcleos | Engine: %1 Kerne | Moteur : %1 cœurs | 引擎：%1 核
Engine: one core | Motor: un núcleo | Engine: ein Kern | Moteur : un cœur | 引擎：单核
Engrave the bend lines | Grabar las líneas de plegado | Biegelinien gravieren | Graver les lignes de pli | 刻印折弯线
Enter on straight edges, never on corners | Entrar por tramos rectos, nunca por esquinas | An geraden Kanten einstechen, nie an Ecken | Entrer sur les bords droits, jamais dans les coins | 从直边切入，不在拐角切入
Every (across) | Cada (a lo ancho) | Abstand (waagerecht) | Tous les (en largeur) | 间隔（横向）
Every (down) | Cada (a lo alto) | Abstand (senkrecht) | Tous les (en hauteur) | 间隔（纵向）
Every job you make is kept here by itself, to open it again where you left it. | Cada trabajo que haces se guarda aquí solo, para volver a abrirlo donde lo dejaste. | Jeder Auftrag wird hier von selbst gespeichert, damit du dort weitermachst, wo du warst. | Chaque travail est conservé ici tout seul, pour le rouvrir là où vous l'avez laissé. | 每个任务都会自动保存在这里，可从上次离开的地方继续。
Every part fits | Todas las piezas caben | Alle Teile passen | Toutes les pièces rentrent | 所有零件都放得下
Every sheet as DXF (.zip) | Todas las chapas en DXF (.zip) | Alle Tafeln als DXF (.zip) | Toutes les tôles en DXF (.zip) | 所有板材导出 DXF（.zip）
Example: brackets and flanges | Ejemplo: soportes y bridas | Beispiel: Halter und Flansche | Exemple : supports et brides | 示例：支架和法兰
Export | Exportar | Exportieren | Exporter | 导出
Fill | Llenar | Füllen | Remplir | 填充
Fill the room left with this part | Llenar el hueco que queda con esta pieza | Den freien Platz mit diesem Teil füllen | Remplir la place libre avec cette pièce | 用此零件填满剩余空间
filler | relleno | Füllteil | remplissage | 填充
Filler: only in the room left over | Relleno: solo en el hueco que sobre | Füllteil: nur im übrigen Platz | Remplissage : seulement dans la place restante | 填充件：只放在剩余空间
Find a job | Buscar un trabajo | Auftrag suchen | Chercher un travail | 查找任务
Find a part | Buscar pieza | Teil suchen | Chercher une pièce | 查找零件
Find anything | Buscar cualquier cosa | Alles finden | Tout trouver | 搜索功能
First layout on each sheet, without looking for a better one. | Primer anidado en cada chapa, sin buscar uno mejor. | Erste Schachtelung je Tafel, ohne nach einer besseren zu suchen. | Première imbrication sur chaque tôle, sans chercher mieux. | 每种板材的首次排样，未进一步优化。
Fit | Ajustar | Einpassen | Ajuster | 适应
Fit the sheet to the screen | Ajustar la chapa a la pantalla | Tafel an den Bildschirm anpassen | Ajuster la tôle à l'écran | 板材适应屏幕
For | Para | Für | Pour | 致
Forget %1 | Olvidar %1 | %1 vergessen | Oublier %1 | 移除 %1
Forty shapes to measure, and yours | Cuarenta formas a medida, y las tuyas | Vierzig Formen nach Maß, und deine | Quarante formes sur mesure, et les vôtres | 四十种参数化形状和你的零件
Free software (MIT licence) | Software libre (licencia MIT) | Freie Software (MIT-Lizenz) | Logiciel libre (licence MIT) | 自由软件（MIT 许可证）
From the left | Desde la izquierda | Von links | Depuis la gauche | 距左边
From the top | Desde arriba | Von oben | Depuis le haut | 距上边
Full power (S) | Potencia máxima (S) | Volle Leistung (S) | Pleine puissance (S) | 最大功率（S）
G0 and G1 only when they change | G0 y G1 solo cuando cambian | G0 und G1 nur bei Wechsel | G0 et G1 seulement s'ils changent | G0、G1 仅在变化时输出
Gap between parts | Separación entre piezas | Abstand zwischen Teilen | Écart entre pièces | 零件间距
Go to a step | Ir a un paso | Zu einem Schritt gehen | Aller à une étape | 跳到某一步
Groups | Grupos | Gruppen | Groupes | 分组
Head protection | Protección del cabezal | Kopfschutz | Protection de la tête | 切割头保护
Height | Alto | Höhe | Hauteur | 高度
Height of the capitals | Altura de las mayúsculas | Höhe der Großbuchstaben | Hauteur des capitales | 大写字母高度
Hole Ø | Agujero Ø | Loch Ø | Trou Ø | 孔 Ø
Holes on a circle (bolts) | Agujeros en círculo (tornillos) | Löcher auf einem Kreis (Schrauben) | Trous sur un cercle (boulons) | 圆周分布孔（螺栓）
How many | Cuántos | Wie viele | Combien | 数量
How many fit on a sheet? | ¿Cuántas caben en una chapa? | Wie viele passen auf eine Tafel? | Combien en rentre-t-il sur une tôle ? | 一张板材能放多少？
Import | Importar | Importieren | Importer | 导入
In all | En total | Insgesamt | En tout | 总数
In columns, left to right | En columnas, de izquierda a derecha | In Spalten, von links nach rechts | En colonnes, de gauche à droite | 按列，从左到右
In inches | En pulgadas | In Zoll | En pouces | 英寸
Invert: what is light is material | Invertir: lo claro es material | Umkehren: Helles ist Material | Inverser : le clair est la matière | 反转：浅色为材料
It does not fit on the sheet. | No cabe en la chapa. | Passt nicht auf die Tafel. | Elle ne rentre pas dans la tôle. | 放不进板材。
It has a Z axis (router) | Tiene eje Z (fresadora) | Hat eine Z-Achse (Fräse) | Elle a un axe Z (fraiseuse) | 有 Z 轴（铣床）
It is a remnant (used up first) | Es un retal (se gasta primero) | Es ist ein Rest (wird zuerst verbraucht) | C'est une chute (utilisée en premier) | 这是余料（优先使用）
Keep in my library | Guardar en mi biblioteca | In meiner Bibliothek speichern | Garder dans ma bibliothèque | 存入我的零件库
Keep the head away from pieces that may tip | Alejar el cabezal de las piezas que puedan volcar | Kopf von Teilen fernhalten, die kippen können | Éloigner la tête des pièces qui peuvent basculer | 让切割头避开可能翘起的零件
Keep the remnant of this job | Guardar el retal de este trabajo | Rest dieses Auftrags aufheben | Garder la chute de ce travail | 保存此任务的余料
Kerf | Sangría | Schnittfuge | Saignée | 割缝
Kerf and Z axis | Sangría y eje Z | Schnittfuge und Z-Achse | Saignée et axe Z | 割缝与 Z 轴
Keyboard | Teclado | Tastatur | Clavier | 键盘
kg each | kg unidad | kg je Stück | kg l'unité | 单件千克
Language | Idioma | Sprache | Langue | 语言
Laser 3 kW | Láser 3 kW | Laser 3 kW | Laser 3 kW | 激光 3 kW
Lead-in | Entrada | Anfahrweg | Amorce | 引入线
Lead-in as an arc | Entrada en arco | Anfahrt als Bogen | Amorce en arc | 圆弧引入
Lead-out | Salida | Abfahrweg | Sortie | 引出线
Left | Izquierda | Links | Gauche | 左
Library of shapes | Biblioteca de formas | Formenbibliothek | Bibliothèque de formes | 形状库
Light look | Aspecto claro | Helles Aussehen | Aspect clair | 浅色外观
line %1 | línea %1 | Zeile %1 | ligne %1 | 第 %1 行
List emptied. Undo brings it back. | Lista vaciada. Deshacer la recupera. | Liste geleert. Rückgängig holt sie zurück. | Liste vidée. Annuler la rétablit. | 列表已清空。可撤销恢复。
Load the example | Cargar el ejemplo | Beispiel laden | Charger l'exemple | 加载示例
Look | Aspecto | Aussehen | Aspect | 外观
Look at the program before using it. | Revisa el programa antes de usarlo. | Prüfe das Programm, bevor du es verwendest. | Vérifiez le programme avant de l'utiliser. | 使用前请检查程序。
Look for a better one | Buscar uno mejor | Nach einem besseren suchen | Chercher mieux | 继续优化
Looking for a better one · %1 · %2 | Buscando uno mejor · %1 · %2 | Suche nach einem besseren · %1 · %2 | Recherche d'une meilleure · %1 · %2 | 正在优化 · %1 · %2
Loops on corners | Bucles en las esquinas | Schleifen an Ecken | Boucles dans les coins | 拐角绕圈
Loose letters | Letras sueltas | Einzelne Buchstaben | Lettres séparées | 单独字母
Loose letters or a sign | Letras sueltas o un rótulo | Einzelne Buchstaben oder ein Schild | Lettres séparées ou une enseigne | 单独字母或招牌
Machine | Máquina | Maschine | Machine | 机床
Machine cost | Coste de máquina | Maschinenkosten | Coût machine | 机床成本
Machine saved: %1. | Máquina guardada: %1. | Maschine gespeichert: %1. | Machine enregistrée : %1. | 机床已保存：%1。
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
Measure (M) | Medir (M) | Messen (M) | Mesurer (M) | 测量 (M)
Measures | Medidas | Maße | Cotes | 尺寸
Micro-joint length | Largo del microunión | Länge der Mikroverbindung | Longueur de la micro-attache | 微连接长度
Micro-joints per part | Microuniones por pieza | Mikroverbindungen je Teil | Micro-attaches par pièce | 每个零件的微连接
Mine | Míos | Eigene | Les miens | 我的
Mirror | Espejo | Spiegeln | Miroir | 镜像
Mirror ↔ | Espejo ↔ | Spiegeln ↔ | Miroir ↔ | 镜像 ↔
Mirror ↕ | Espejo ↕ | Spiegeln ↕ | Miroir ↕ | 镜像 ↕
More | Más | Mehr | Plus | 更多
More about the list | Más sobre la lista | Mehr zur Liste | Plus sur la liste | 列表选项
More cutting settings | Más ajustes de corte | Weitere Schneideinstellungen | Plus de réglages de coupe | 更多切割设置
Move it 1 mm (10 with Shift) | Moverla 1 mm (10 con Mayús) | 1 mm verschieben (10 mit Umschalt) | La déplacer de 1 mm (10 avec Maj) | 移动 1 毫米（按 Shift 为 10）
Multiply every quantity by | Multiplicar todas las cantidades por | Alle Mengen multiplizieren mit | Multiplier toutes les quantités par | 所有数量乘以
My jobs | Mis trabajos | Meine Aufträge | Mes travaux | 我的任务
My machine | Mi máquina | Meine Maschine | Ma machine | 我的机床
My postprocessors | Mis postprocesadores | Meine Postprozessoren | Mes post-processeurs | 我的后处理器
My tables | Mis tablas | Meine Tabellen | Mes tables | 我的参数表
Name of the machine | Nombre de la máquina | Name der Maschine | Nom de la machine | 机床名称
Names on the parts | Nombres en las piezas | Namen auf den Teilen | Noms sur les pièces | 显示零件名称
Names on the parts (N) | Nombres en las piezas (N) | Namen auf den Teilen (N) | Noms sur les pièces (N) | 显示零件名称 (N)
Names on the parts, measure | Nombres en las piezas, medir | Namen auf den Teilen, messen | Noms sur les pièces, mesurer | 零件名称、测量
Nearest next (least travel) | La más cercana (menos recorrido) | Nächste zuerst (wenig Leerweg) | La plus proche (moins de déplacement) | 最近优先（空程最少）
Nest | Anidar | Schachteln | Imbriquer | 排样
Nest again | Anidar otra vez | Erneut schachteln | Imbriquer à nouveau | 重新排样
Nest the parts first. | Primero anida las piezas. | Schachtle zuerst die Teile. | Imbriquez d'abord les pièces. | 请先排样。
Nest your parts on the sheet | Anida tus piezas en la chapa | Schachtle deine Teile auf der Tafel | Imbriquez vos pièces sur la tôle | 把零件排到板材上
Nesting | Anidado | Schachtelung | Imbrication | 排样
Nesting on each one… %1 of %2 | Anidando en cada una… %1 de %2 | Schachteln auf jeder… %1 von %2 | Imbrication sur chacune… %1 sur %2 | 逐一排样… %1 / %2
Nesting settings | Ajustes del anidado | Schachtelungs-Einstellungen | Réglages de l'imbrication | 排样设置
Nesting… | Anidando… | Schachteln… | Imbrication… | 排样中…
New job | Trabajo nuevo | Neuer Auftrag | Nouveau travail | 新任务
No | No | Nein | Non | 不
No accents in the comments | Comentarios sin acentos | Keine Umlaute in Kommentaren | Pas d'accents dans les commentaires | 注释不含特殊字符
No closed parts found in %1. | No hay piezas cerradas en %1. | Keine geschlossenen Teile in %1. | Aucune pièce fermée dans %1. | %1 中没有闭合零件。
No jobs yet | Todavía no hay trabajos | Noch keine Aufträge | Pas encore de travaux | 还没有任务
No part will go there: clamps, a damaged area, a corner already used. Drag on the sheet to draw one. | Ahí no irá ninguna pieza: garras, una zona dañada, una esquina ya usada. Arrastra sobre la chapa para dibujar una. | Dort kommt kein Teil hin: Klemmen, eine beschädigte Stelle, eine schon benutzte Ecke. Ziehe auf der Tafel, um eine zu zeichnen. | Aucune pièce n'ira là : pinces, zone abîmée, coin déjà utilisé. Glissez sur la tôle pour en dessiner une. | 此处不放零件：夹钳、损坏区域、已使用的角落。在板材上拖动即可绘制。
No shape has all of those words. | Ninguna forma tiene todas esas palabras. | Keine Form enthält alle diese Wörter. | Aucune forme ne contient tous ces mots. | 没有匹配的形状。
None of mine | Ninguna de las mías | Keine von meinen | Aucune des miennes | 不使用
None: the speeds I write | Ninguna: las velocidades que escribo | Keine: die Werte, die ich eingebe | Aucune : les vitesses que je saisis | 无：使用手动输入的速度
Not saved yet | Sin guardar todavía | Noch nicht gespeichert | Pas encore enregistré | 尚未保存
Nothing by that name. | No hay nada con ese nombre. | Nichts mit diesem Namen. | Rien de ce nom. | 没有匹配的功能。
Nothing of this material and thickness. | No hay nada de este material y espesor. | Nichts in diesem Material und dieser Dicke. | Rien de cette matière et de cette épaisseur. | 没有此材料和厚度的板材。
Now | Ahora | Jetzt | Actuel | 当前
Offset off | Quitar compensación | Kompensation aus | Correction arrêtée | 关闭补偿
Offset on | Poner compensación | Kompensation ein | Correction activée | 开启补偿
One flange too short for the die (%1 mm). | Un ala demasiado corta para la matriz (%1 mm). | Ein Schenkel zu kurz für die Matrize (%1 mm). | Une aile trop courte pour la matrice (%1 mm). | 有一个翼边对模具来说太短（%1 毫米）。
One hole %1 mm from a bend line: the bend will pull it out of shape. | Un agujero a %1 mm de un pliegue: el pliegue lo deformará. | Ein Loch %1 mm neben einer Biegelinie: die Biegung verzieht es. | Un trou à %1 mm d'un pli : le pli le déformera. | 有一个孔距折弯线 %1 毫米：折弯会使其变形。
One hole is not inside the outline. | Un agujero no está dentro del contorno. | Ein Loch liegt nicht in der Kontur. | Un trou n'est pas à l'intérieur du contour. | 有一个孔不在轮廓内。
One hole smaller than the thickness (%1 mm): it may come out conical, or not at all. | Un agujero más pequeño que el espesor (%1 mm): puede salir cónico o no salir. | Ein Loch kleiner als die Blechdicke (%1 mm): es kann konisch werden oder misslingen. | Un trou plus petit que l'épaisseur (%1 mm) : il peut sortir conique, ou pas du tout. | 有一个孔小于板厚（%1 毫米）：可能呈锥形或切不出来。
One less: %1 | Una menos: %1 | Eins weniger: %1 | Une de moins : %1 | 减少一个：%1
One more copy | Una copia más | Eine Kopie mehr | Une copie de plus | 再加一个
One more: %1 | Una más: %1 | Eins mehr: %1 | Une de plus : %1 | 增加一个：%1
One part has something to look at. | Una pieza tiene algo que revisar. | Bei einem Teil gibt es etwas zu prüfen. | Une pièce a quelque chose à vérifier. | 有一个零件需要检查。
One place where the material is narrower than the thickness (%1 mm): between holes or near the edge. | Una zona donde el material es más estrecho que el espesor (%1 mm): entre agujeros o junto al borde. | Eine Stelle, an der das Material schmaler als die Blechdicke ist (%1 mm): zwischen Löchern oder am Rand. | Un endroit où la matière est plus étroite que l'épaisseur (%1 mm) : entre des trous ou près du bord. | 有一处材料窄于板厚（%1 毫米）：孔之间或靠近边缘。
One plate with the text cut through it | Una placa con el texto calado | Eine Platte mit ausgeschnittenem Text | Une plaque avec le texte découpé | 镂空文字的板
Only %1, %2 mm | Solo %1, %2 mm | Nur %1, %2 mm | Seulement %1, %2 mm | 仅 %1，%2 毫米
Only DXF and SVG drawings can be added. | Solo se pueden añadir dibujos DXF y SVG. | Nur DXF- und SVG-Zeichnungen können hinzugefügt werden. | Seuls les dessins DXF et SVG peuvent être ajoutés. | 只能添加 DXF 和 SVG 图纸。
Only mark | Solo marcar | Nur markieren | Marquer seulement | 仅标记
Open now | Abierto ahora | Jetzt geöffnet | Ouvert | 当前打开
Opened %1. | Abierto %1. | %1 geöffnet. | %1 ouvert. | 已打开 %1。
Over | En | Über | Sur | 范围
Overcut | Sobrecorte | Überschnitt | Surcoupe | 过切
Part | Pieza | Teil | Pièce | 零件
Parts | Piezas | Teile | Pièces | 零件
Pause | Pausa | Pause | Pause | 暂停
Pieces of | Trozos de | Stücke von | Morceaux de | 每块
Pierce time | Tiempo de perforación | Einstechzeit | Temps de perçage | 穿孔时间
Pierces | Perforaciones | Einstiche | Perçages | 穿孔次数
Placing the parts · %1 of %2 | Colocando las piezas · %1 de %2 | Teile werden platziert · %1 von %2 | Placement des pièces · %1 sur %2 | 正在放置零件 · %1 / %2
Plastic | Plástico | Kunststoff | Plastique | 塑料
Plate cut through | Placa calada | Platte mit Ausschnitt | Plaque ajourée | 镂空板
Play | Reproducir | Abspielen | Lecture | 播放
Pressure | Presión | Druck | Pression | 压力
Preview | Vista previa | Vorschau | Aperçu | 预览
Price each | Precio unidad | Stückpreis | Prix unitaire | 单价
Program | Programa | Programm | Programme | 程序
Program number | Número de programa | Programmnummer | Numéro de programme | 程序号
Put it in the middle | Ponerlo en el centro | In die Mitte setzen | Le mettre au milieu | 放在中间
Quote | Presupuesto | Angebot | Devis | 报价
Ready to cut · %1 cm² | Lista para cortar · %1 cm² | Schnittbereit · %1 cm² | Prête à couper · %1 cm² | 可以切割 · %1 平方厘米
Ready to nest | Listo para anidar | Bereit zum Schachteln | Prêt à imbriquer | 可以排样了
Rectangle | Rectángulo | Rechteck | Rectangle | 矩形
Rectangle %1 × %2 | Rectángulo %1 × %2 | Rechteck %1 × %2 | Rectangle %1 × %2 | 矩形 %1 × %2
Redo | Rehacer | Wiederholen | Rétablir | 重做
Redo (Ctrl+Y) | Rehacer (Ctrl+Y) | Wiederholen (Strg+Y) | Rétablir (Ctrl+Y) | 重做 (Ctrl+Y)
Remnant of %1 × %2 mm kept in the stock. | Retal de %1 × %2 mm guardado en el almacén. | Rest von %1 × %2 mm im Lager gespeichert. | Chute de %1 × %2 mm gardée dans le stock. | %1 × %2 毫米的余料已存入库存。
Remnant of %1, sheet %2 | Retal de %1, chapa %2 | Rest von %1, Tafel %2 | Chute de %1, tôle %2 | %1 的余料，板材 %2
Remove | Quitar | Entfernen | Retirer | 移除
Remove from the sheet | Quitar de la chapa | Von der Tafel entfernen | Retirer de la tôle | 从板材移除
Remove from the sheet (Del) | Quitar de la chapa (Supr) | Von der Tafel entfernen (Entf) | Retirer de la tôle (Suppr) | 从板材移除 (Del)
Remove it from the sheet | Quitarla de la chapa | Von der Tafel entfernen | La retirer de la tôle | 从板材移除
Remove the hole | Quitar el agujero | Loch entfernen | Retirer le trou | 移除孔
Remove the outline | Quitar el contorno | Kontur entfernen | Retirer le contour | 移除轮廓
Remove the point | Quitar el punto | Punkt entfernen | Retirer le point | 移除点
Remove the zone | Quitar la zona | Zone entfernen | Retirer la zone | 移除区域
Rename | Cambiar nombre | Umbenennen | Renommer | 重命名
Rename the job | Cambiar el nombre del trabajo | Auftrag umbenennen | Renommer le travail | 重命名任务
Repeat | Repetir | Wiederholen | Répéter | 重复
Repeat the hole | Repetir el agujero | Loch wiederholen | Répéter le trou | 重复孔
Repeat the hole… | Repetir el agujero… | Loch wiederholen… | Répéter le trou… | 重复孔…
Report a problem or ask for something | Avisar de un fallo o pedir algo | Fehler melden oder etwas wünschen | Signaler un problème ou demander quelque chose | 报告问题或提出需求
Result | Resultado | Ergebnis | Résultat | 结果
Reusable remnant · %1 × %2 | Retal reutilizable · %1 × %2 | Wiederverwendbarer Rest · %1 × %2 | Chute réutilisable · %1 × %2 | 可再利用余料 · %1 × %2
Right | Derecha | Rechts | Droite | 右
Round hole | Agujero redondo | Rundes Loch | Trou rond | 圆孔
Safe height, mm | Altura segura, mm | Sicherheitshöhe, mm | Hauteur de sécurité, mm | 安全高度，毫米
Save as my machine… | Guardar como mi máquina… | Als meine Maschine speichern… | Enregistrer comme ma machine… | 存为我的机床…
Save the changes | Guardar los cambios | Änderungen speichern | Enregistrer les modifications | 保存更改
Save the job as a file | Guardar el trabajo en un archivo | Auftrag als Datei speichern | Enregistrer le travail dans un fichier | 将任务保存为文件
Saved %1 min ago | Guardado hace %1 min | Vor %1 Min. gespeichert | Enregistré il y a %1 min | %1 分钟前已保存
Saved %1. | Guardado %1. | %1 gespeichert. | %1 enregistré. | 已保存 %1。
Saved in this browser | Guardado en este navegador | In diesem Browser gespeichert | Enregistré dans ce navigateur | 已保存在此浏览器
Search | Buscar | Suchen | Rechercher | 搜索
See and change the tables… | Ver y cambiar las tablas… | Tabellen ansehen und ändern… | Voir et modifier les tables… | 查看和修改参数表…
Select | Elegir | Auswählen | Choisir | 选择
Send to the machine | Enviar a la máquina | An die Maschine senden | Envoyer à la machine | 发送到机床
Set %1 | Poner %1 | %1 übernehmen | Mettre %1 | 设为 %1
Set-up (units, absolute, plane) | Preparación (unidades, absoluto, plano) | Einrichtung (Einheiten, absolut, Ebene) | Préparation (unités, absolu, plan) | 初始设置（单位、绝对、平面）
Settings | Ajustes | Einstellungen | Réglages | 设置
Shape | Forma | Form | Forme | 形状
Sheet | Chapa | Tafel | Tôle | 板材
sheet | chapa | tafel | tole | 板材
Sheet %1 | Chapa %1 | Tafel %1 | Tôle %1 | 板材 %1
sheet %1 | chapa %1 | Tafel %1 | tôle %1 | 板材 %1
Sheet %1 as DXF | Chapa %1 en DXF | Tafel %1 als DXF | Tôle %1 en DXF | 板材 %1 导出 DXF
Sheet %1 as SVG | Chapa %1 en SVG | Tafel %1 als SVG | Tôle %1 en SVG | 板材 %1 导出 SVG
Sheet %1 · DXF | Chapa %1 · DXF | Tafel %1 · DXF | Tôle %1 · DXF | 板材 %1 · DXF
Sheet change | Cambio de chapa | Tafelwechsel | Changement de tôle | 换板时间
Sheets | Chapas | Tafeln | Tôles | 板材数
sheets %1 | chapas %1 | Tafeln %1 | tôles %1 | 板材 %1
Shelf 2 | Estantería 2 | Regal 2 | Étagère 2 | 2 号货架
Shop sheet | Hoja de taller | Werkstattblatt | Fiche d'atelier | 车间单
Show the cutting order on the sheet | Ver el orden de corte en la chapa | Schneidreihenfolge auf der Tafel zeigen | Afficher l'ordre de coupe sur la tôle | 在板材上显示切割顺序
sign %1 | rotulo %1 | schild %1 | enseigne %1 | 招牌 %1
Simulation of the cutting | Simulación del corte | Simulation des Schneidens | Simulation de la coupe | 切割模拟
Size | Tamaño | Größe | Taille | 尺寸
Some holes touch each other. | Algunos agujeros se tocan. | Einige Löcher berühren sich. | Des trous se touchent. | 有些孔互相接触。
Something to look at in %1 | Algo que revisar en %1 | Etwas zu prüfen bei %1 | Quelque chose à vérifier dans %1 | %1 有需要检查之处
Source code and help | Código fuente y ayuda | Quellcode und Hilfe | Code source et aide | 源代码与帮助
Space between letters | Espacio entre letras | Buchstabenabstand | Espace entre lettres | 字母间距
Speed | Velocidad | Geschwindigkeit | Vitesse | 速度
Spindle speed, rpm | Giro del husillo, rpm | Spindeldrehzahl, U/min | Vitesse de broche, tr/min | 主轴转速，转/分
Spread the heat | Repartir el calor | Wärme verteilen | Répartir la chaleur | 分散热量
Stainless AISI 304 | Inoxidable AISI 304 | Edelstahl AISI 304 | Inox AISI 304 | 不锈钢 AISI 304
Stainless AISI 316 | Inoxidable AISI 316 | Edelstahl AISI 316 | Inox AISI 316 | 不锈钢 AISI 316
Starting the engine… | Arrancando el motor… | Engine wird gestartet… | Démarrage du moteur… | 正在启动引擎…
Steel S235 | Acero S235 | Stahl S235 | Acier S235 | 钢 S235
Steel S355 | Acero S355 | Stahl S355 | Acier S355 | 钢 S355
stencil | plantilla | Schablone | pochoir | 镂空模板
Steps of the job | Pasos del trabajo | Schritte des Auftrags | Étapes du travail | 任务步骤
Stock of sheets and remnants | Almacén de chapas y retales | Lager: Tafeln und Reste | Stock de tôles et chutes | 板材与余料库存
Stop | Parar | Stopp | Arrêter | 停止
Support Nestalis | Apoyar a Nestalis | Nestalis unterstützen | Soutenir Nestalis | 支持 Nestalis
Table | Tabla | Tabelle | Table | 参数表
Take %1 out | Descontar %1 | %1 abbuchen | Retirer %1 | 扣除 %1 张
Take it to another sheet | Llevarla a otra chapa | Auf eine andere Tafel bringen | L'amener sur une autre tôle | 移到另一张板材
Tap a part to move, turn or copy it. | Toca una pieza para moverla, girarla o copiarla. | Tippe auf ein Teil, um es zu verschieben, zu drehen oder zu kopieren. | Touchez une pièce pour la déplacer, la tourner ou la copier. | 点按零件可移动、旋转或复制。
That could not be done: %1 | No se ha podido hacer: %1 | Das ging nicht: %1 | Impossible : %1 | 无法完成：%1
That font could not be read. | No se ha podido leer esa fuente. | Diese Schrift konnte nicht gelesen werden. | Cette police n'a pas pu être lue. | 无法读取该字体。
That is not a cutting table: %1 | Eso no es una tabla de corte: %1 | Das ist keine Schneidtabelle: %1 | Ce n'est pas une table de coupe : %1 | 这不是切割参数表：%1
That job is no longer in this browser. | Ese trabajo ya no está en este navegador. | Dieser Auftrag ist nicht mehr in diesem Browser. | Ce travail n'est plus dans ce navigateur. | 该任务已不在此浏览器中。
The built-in ones are not changed: copy the one most like your control and write what yours needs. You can also bring the ones you made in the desktop program. | Los de serie no se cambian: copia el que más se parezca a tu control y escribe lo que necesite el tuyo. También puedes traer los que hiciste en el programa de escritorio. | Die mitgelieferten werden nicht geändert: Kopiere den, der deiner Steuerung am ähnlichsten ist, und passe ihn an. Du kannst auch die aus dem Desktop-Programm übernehmen. | Ceux fournis ne se modifient pas : copiez celui qui ressemble le plus à votre commande et adaptez-le. Vous pouvez aussi importer ceux du programme de bureau. | 内置的不可更改：请复制最接近你控制系统的一个再修改。也可以导入桌面程序中创建的后处理器。
The cheapest | La más barata | Am günstigsten | La moins chère | 最便宜
The chosen part: %1 | La pieza elegida: %1 | Das gewählte Teil: %1 | La pièce choisie : %1 | 选中的零件：%1
The control offsets the kerf (G41) | El control compensa la sangría (G41) | Die Steuerung kompensiert die Schnittfuge (G41) | La commande corrige la saignée (G41) | 控制系统补偿割缝（G41）
The drawing of the part | El dibujo de la pieza | Die Zeichnung des Teils | Le dessin de la pièce | 零件图
The first lines of the program | Las primeras líneas del programa | Die ersten Zeilen des Programms | Les premières lignes du programme | 程序的前几行
The job (to open it again) | El trabajo (para volver a abrirlo) | Der Auftrag (zum erneuten Öffnen) | Le travail (pour le rouvrir) | 任务文件（以便再次打开）
The last sheet leaves no remnant worth keeping. | La última chapa no deja un retal que merezca guardar. | Die letzte Tafel lässt keinen brauchbaren Rest. | La dernière tôle ne laisse pas de chute utile. | 最后一张板材没有值得保留的余料。
The middles of %1 letters (o, a, 8…) will fall out. A stencil font keeps them. | Los centros de %1 letras (o, a, 8…) se caerán. Una fuente de plantilla los conserva. | Die Mitten von %1 Buchstaben (o, a, 8…) fallen heraus. Eine Schablonenschrift hält sie. | Les centres de %1 lettres (o, a, 8…) tomberont. Une police pochoir les garde. | %1 个字母（o、a、8…）的中心会掉落。使用镂空模板字体可保留。
The nested sheet | La chapa anidada | Die geschachtelte Tafel | La tôle imbriquée | 排样后的板材
The nesting failed: %1 | El anidado ha fallado: %1 | Die Schachtelung ist fehlgeschlagen: %1 | L'imbrication a échoué : %1 | 排样失败：%1
The outline has no area. | El contorno no tiene área. | Die Kontur hat keine Fläche. | Le contour n'a pas de surface. | 轮廓没有面积。
The parts or the sheet changed: nest again to update. | Las piezas o la chapa han cambiado: anida otra vez para actualizar. | Teile oder Tafel haben sich geändert: erneut schachteln. | Les pièces ou la tôle ont changé : imbriquez à nouveau. | 零件或板材已更改：请重新排样。
The program of this job | El programa de este trabajo | Das Programm dieses Auftrags | Le programme de ce travail | 此任务的程序
The sheet before, the next one | La chapa anterior, la siguiente | Vorherige, nächste Tafel | La tôle précédente, la suivante | 上一张、下一张板材
The sheet with its zones | La chapa con sus zonas | Die Tafel mit ihren Zonen | La tôle avec ses zones | 板材及其区域
The slats run along the sheet | Las lamas van a lo largo de la chapa | Die Stege laufen längs der Tafel | Les lames vont dans la longueur de la tôle | 支撑条沿板长方向
The stock is empty | El almacén está vacío | Das Lager ist leer | Le stock est vide | 库存为空
The table has nothing for this material and thickness: the speeds stay as they are. | La tabla no tiene nada para este material y espesor: las velocidades se quedan como están. | Die Tabelle hat nichts für dieses Material und diese Dicke: Die Werte bleiben, wie sie sind. | La table n'a rien pour cette matière et cette épaisseur : les vitesses restent telles quelles. | 参数表中没有此材料和厚度：速度保持不变。
The whole part | Toda la pieza | Das ganze Teil | Toute la pièce | 整个零件
There are only %1 in the stock. | Solo hay %1 en el almacén. | Es sind nur %1 auf Lager. | Il n'y en a que %1 en stock. | 库存只有 %1 张。
There is no room for another one. | No cabe otra. | Kein Platz für ein weiteres. | Il n'y a pas de place pour une autre. | 放不下更多了。
Filling the sheet… | Llenando la chapa… | Tafel wird gefüllt … | Remplissage de la tôle… | 正在填充板材…
There is no room for it there. | No cabe ahí. | Dort ist kein Platz dafür. | Elle ne rentre pas là. | 那里放不下。
There were %1 in the stock and the job uses %2. | Había %1 en el almacén y el trabajo usa %2. | Es waren %1 auf Lager und der Auftrag braucht %2. | Il y en avait %1 en stock et le travail en utilise %2. | 库存有 %1 张，而任务使用 %2 张。
They are kept in this browser. Save the important ones as a file too. | Se guardan en este navegador. Guarda también los importantes en un archivo. | Sie liegen in diesem Browser. Speichere wichtige auch als Datei. | Ils sont dans ce navigateur. Enregistrez aussi les importants dans un fichier. | 任务保存在此浏览器中。重要任务请另存为文件。
They open in the print window: print them or save them as PDF. | Se abren en la ventana de imprimir: imprímelos o guárdalos como PDF. | Sie öffnen sich im Druckfenster: drucken oder als PDF speichern. | Ils s'ouvrent dans la fenêtre d'impression : imprimez-les ou enregistrez-les en PDF. | 在打印窗口中打开：可打印或另存为 PDF。
Thickness | Espesor | Dicke | Épaisseur | 厚度
This corner | Esta esquina | Diese Ecke | Ce coin | 此角
This part may not be turned. | Esta pieza no se puede girar. | Dieses Teil darf nicht gedreht werden. | Cette pièce ne peut pas être tournée. | 此零件不允许旋转。
Time | Tiempo | Zeit | Temps | 时间
Rounded | Redondeada | Rund | Arrondi | 圆角
Top | Arriba | Oben | Haut | 上
Total (taxes not included) | Total (impuestos no incluidos) | Gesamt (ohne Steuern) | Total (hors taxes) | 合计（不含税）
Travel | Desplazamiento | Leerweg | Déplacement | 空程
Travel speed | Velocidad en vacío | Eilganggeschwindigkeit | Vitesse à vide | 空程速度
Try the example | Probar el ejemplo | Beispiel ausprobieren | Essayer l'exemple | 试试示例
Turn | Girar | Drehen | Tourner | 旋转
Turn (R) | Girar (R) | Drehen (R) | Tourner (R) | 旋转 (R)
Turn the chosen part | Girar la pieza elegida | Gewähltes Teil drehen | Tourner la pièce choisie | 旋转选中的零件
Turn the parts | Giros | Drehen | Rotations | 旋转
Turn this part | Giros de esta pieza | Drehen dieses Teils | Rotations de cette pièce | 此零件的旋转
Two-digit codes (G01, M03) | Códigos de dos cifras (G01, M03) | Zweistellige Codes (G01, M03) | Codes à deux chiffres (G01, M03) | 两位代码（G01、M03）
Undo | Deshacer | Rückgängig | Annuler | 撤销
Undo (Ctrl+Z) | Deshacer (Ctrl+Z) | Rückgängig (Strg+Z) | Annuler (Ctrl+Z) | 撤销 (Ctrl+Z)
Undo and redo | Deshacer y rehacer | Rückgängig und wiederholen | Annuler et rétablir | 撤销和重做
Untitled job | Trabajo sin nombre | Unbenannter Auftrag | Travail sans nom | 未命名任务
Up | Arriba | Oben | Haut | 向上
urgent | urgente | dringend | urgente | 加急
Urgent: on the first sheets | Urgente: en las primeras chapas | Dringend: auf den ersten Tafeln | Urgente : sur les premières tôles | 加急：放在前几张板材
Use it for my machine | Usarla en mi máquina | Für meine Maschine verwenden | L'utiliser pour ma machine | 用于我的机床
Uses one core of this device | Usa un núcleo de este equipo | Nutzt einen Kern dieses Geräts | Utilise un cœur de cet appareil | 使用本设备的 1 个核心
Uses the %1 cores of this device | Usa los %1 núcleos de este equipo | Nutzt die %1 Kerne dieses Geräts | Utilise les %1 cœurs de cet appareil | 使用本设备的 %1 个核心
Wait ({s} seconds, {ms} milliseconds) | Espera ({s} segundos, {ms} milisegundos) | Warten ({s} Sekunden, {ms} Millisekunden) | Attente ({s} secondes, {ms} millisecondes) | 等待（{s} 秒，{ms} 毫秒）
Wait while piercing | Esperar al perforar | Beim Einstechen warten | Attendre au perçage | 穿孔时等待
Washer Ø%1 / Ø%2 | Arandela Ø%1 / Ø%2 | Scheibe Ø%1 / Ø%2 | Rondelle Ø%1 / Ø%2 | 垫圈 Ø%1 / Ø%2
Weight | Peso | Gewicht | Poids | 重量
What do you want to do? | ¿Qué quieres hacer? | Was möchtest du tun? | Que voulez-vous faire ? | 你想做什么？
What to make | Qué hacer | Was erstellen | Que faire | 制作内容
Where it is | Dónde está | Wo es liegt | Où elle est | 存放位置
Which sheet suits this job? | ¿Qué chapa le va a este trabajo? | Welche Tafel passt zu diesem Auftrag? | Quelle tôle convient à ce travail ? | 哪种板材适合此任务？
Which way | Hacia dónde | Richtung | Sens | 方向
Width | Ancho | Breite | Largeur | 宽度
With a table, the speed, the piercing, the gas and the kerf follow the material and the thickness of the sheet. The built-in ones are rough figures: copy one and write your machine’s. | Con una tabla, la velocidad, la perforación, el gas y la sangría siguen al material y al espesor de la chapa. Las de serie son cifras orientativas: copia una y escribe las de tu máquina. | Mit einer Tabelle folgen Geschwindigkeit, Einstechen, Gas und Schnittfuge dem Material und der Dicke der Tafel. Die mitgelieferten sind Richtwerte: Kopiere eine und trage die deiner Maschine ein. | Avec une table, la vitesse, le perçage, le gaz et la saignée suivent la matière et l'épaisseur de la tôle. Celles fournies sont indicatives : copiez-en une et saisissez celles de votre machine. | 使用参数表后，速度、穿孔、气体和割缝会随板材的材料和厚度变化。内置数据仅供参考：请复制一份并填写你机床的数据。
With exact measures | Con medidas exactas | Mit genauen Maßen | Avec des cotes exactes | 精确尺寸
Wood | Madera | Holz | Bois | 木材
Working… | Trabajando… | Wird bearbeitet… | En cours… | 处理中…
Write down the sheets you have and keep the remnants of your jobs: you can nest on them later, and compare them with new sheets. | Apunta las chapas que tienes y guarda los retales de tus trabajos: luego puedes anidar en ellos y compararlos con chapas nuevas. | Trage deine Tafeln ein und hebe die Reste deiner Aufträge auf: Später kannst du darauf schachteln und sie mit neuen Tafeln vergleichen. | Notez les tôles que vous avez et gardez les chutes de vos travaux : vous pourrez y imbriquer plus tard et les comparer à des tôles neuves. | 记录现有板材并保存任务余料：以后可以在其上排样，并与新板材比较。
X and Y only when they change | X e Y solo cuando cambian | X und Y nur bei Änderung | X et Y seulement s'ils changent | X、Y 仅在变化时输出
Y grows upwards | La Y crece hacia arriba | Y wächst nach oben | Y croît vers le haut | Y 轴向上
Zoom in | Acercar | Vergrößern | Zoomer | 放大
Zoom in, out, fit | Acercar, alejar, ajustar | Vergrößern, verkleinern, einpassen | Zoomer, dézoomer, ajuster | 放大、缩小、适应
Zoom out | Alejar | Verkleinern | Dézoomer | 缩小
Ø | Ø | Ø | Ø | Ø
`;

const order: Lang[] = ['en', 'es', 'de', 'fr', 'zh'];
const dicts: Record<string, Record<string, string>> = {};
for (const line of TABLE.split('\n')) {
  if (!line.trim()) continue;
  const cols = line.split(' | ');
  for (let i = 1; i < order.length; i++) {
    if (cols[i]?.trim()) (dicts[order[i]] ??= {})[cols[0]] = cols[0].endsWith(' ') ? cols[i].trim() + ' ' : cols[i].trim();
  }
}
// The postprocessors' names and descriptions, as the desktop program says them (scripts/post-words.py).
for (const l of order.slice(1)) addWords(l, { ...((deskWords as Record<string, Record<string, string>>)[l] ?? {}), ...((postWords as Record<string, Record<string, string>>)[l] ?? {}), ...(dicts[l] ?? {}) });

// The program's comments in the interface's language (those the desktop program has).
commentWords.current = () => (postWords as Record<string, Record<string, string>>)[lang.value] ?? {};
