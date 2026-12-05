# Test manuals as PDF, from two writers (the text is our own, written for the tests).
# Run: python3 make_manuals.py  (reportlab, fpdf2 and pikepdf; DejaVu Sans).
import sys
from reportlab.lib.pagesizes import A4
from reportlab.pdfgen import canvas
from fpdf import FPDF

pages = [
  ["CNC 8055", "Programming manual (a short sample written for the tests of Nestalis)", "Fagor 8055"],
  ["Comments", "Any block may end with a note for the operator. Such a note starts with the",
   "character \";\" (semicolon) and runs to the end of the line.",
   "N10 G00 X0 Y0 ; go to the start"],
  ["Dwell (G04 K)", "Function G04 K makes the machine wait before the next block. K gives the",
   "time in hundredths of a second, format K5 (1 to 99999).", "G04 K50 ; wait 50 hundredths of a second (0.5 s)"],
  ["M codes", "M00  Program stop", "M30  End of program, back to the first block",
   "M07  Cutting device on", "M08  Cutting device off"],
  ["Programación en milímetros: G71. Espera de 50 centésimas: G04 K50.", "Ölstand prüfen – Größe 3 µm, 45°, 10 €"],
]

def reportlab_pdf(path):
    c = canvas.Canvas(path, pagesize=A4)
    for lines in pages:
        y = 780
        for i, line in enumerate(lines):
            c.setFont("Helvetica-Bold" if i == 0 else "Helvetica", 14 if i == 0 else 10)
            c.drawString(60, y, line)
            y -= 18 if i == 0 else 14
        c.showPage()
    c.save()

def fpdf_pdf(path):
    pdf = FPDF()
    pdf.add_font("DejaVu", "", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf")
    for lines in pages:
        pdf.add_page()
        pdf.set_font("DejaVu", size=11)
        for line in lines:
            pdf.multi_cell(180, 6, line, new_x="LMARGIN", new_y="NEXT")
    pdf.output(path)

reportlab_pdf("manual_reportlab.pdf")
fpdf_pdf("manual_fpdf_unicode.pdf")

# The same, saved with object streams and a cross-reference stream (as newer PDF writers do).
import pikepdf
with pikepdf.open("manual_fpdf_unicode.pdf") as pdf:
    pdf.save("manual_object_streams.pdf", object_stream_mode=pikepdf.ObjectStreamMode.generate)

# Protected: they open without a password, but their streams are encrypted (they only forbid
# copying): RC4 40 and 128 bits, AES-128 and AES-256. And one that needs a password to open.
for name, enc in [("rc4_40", pikepdf.Encryption(owner="nestalis", user="", R=2, aes=False, metadata=False)),
                  ("rc4_128", pikepdf.Encryption(owner="nestalis", user="", R=3, aes=False, metadata=False)),
                  ("aes128", pikepdf.Encryption(owner="nestalis", user="", R=4, aes=True)),
                  ("aes256", pikepdf.Encryption(owner="nestalis", user="", R=6)),
                  ("password", pikepdf.Encryption(owner="nestalis", user="secret", R=6))]:
    with pikepdf.open("manual_object_streams.pdf" if name == "aes256" else "manual_reportlab.pdf") as pdf:
        pdf.save("manual_protected_%s.pdf" % name, encryption=enc)
