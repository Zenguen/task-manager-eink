# Gera o PDF de consulta rápida (comandos e teclas) a partir de include/HelpText.h.
# Uso: python tools/gerar_pdf_comandos.py include/HelpText.h comandos.pdf
# Precisa de: pip install reportlab, e das fontes DejaVu (no Linux: fonts-dejavu; no Windows, troque D abaixo).
import re, sys
from reportlab.lib.pagesizes import A4
from reportlab.lib.units import mm
from reportlab.lib import colors
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.platypus import BaseDocTemplate, Frame, PageTemplate, Paragraph, Table, TableStyle, Spacer, KeepTogether, FrameBreak
from reportlab.lib.styles import ParagraphStyle
from xml.sax.saxutils import escape

D='/usr/share/fonts/truetype/dejavu/'
pdfmetrics.registerFont(TTFont('Sans', D+'DejaVuSans.ttf'))
pdfmetrics.registerFont(TTFont('SansB', D+'DejaVuSans-Bold.ttf'))
pdfmetrics.registerFont(TTFont('Mono', D+'DejaVuSansMono.ttf'))
pdfmetrics.registerFont(TTFont('MonoB', D+'DejaVuSansMono-Bold.ttf'))

src=open(sys.argv[1], encoding='utf-8').read()
sections=[]
for m in re.finditer(r'Section \w+ = \{"([^"]+)", \{(.*?)\}\};', src, re.S):
    entries=re.findall(r'\{"([^"]*)", "([^"]*)"\}', m.group(2))
    sections.append((m.group(1), entries))
order=[t for t in re.findall(r's\.push_back\((\w+)\);', src)]
assert len(sections)==len(order)==7, (len(sections), order)

INK=colors.HexColor('#1f2328'); MUTED=colors.HexColor('#57606a'); RULE=colors.HexColor('#d0d7de'); BAND=colors.HexColor('#f3f4f6'); ACC=colors.HexColor('#0b5394')
st_cmd=ParagraphStyle('c', fontName='Mono', fontSize=8.4, leading=10.6, textColor=INK)
st_txt=ParagraphStyle('t', fontName='Sans', fontSize=8.4, leading=10.6, textColor=INK)
st_h=ParagraphStyle('h', fontName='SansB', fontSize=11.5, leading=14, textColor=ACC, spaceBefore=0, spaceAfter=2)
st_note=ParagraphStyle('n', fontName='Sans', fontSize=8.6, leading=11.4, textColor=MUTED)

def code(s):
    s=s.replace("todos|eventos|aniversarios","todos | eventos | aniversarios")
    s=escape(s)
    # placeholders em itálico-cinza
    return re.sub(r'(&lt;[^&]*?&gt;)', r'<font color="#57606a">\1</font>', s)

W=A4[0]; H=A4[1]; M=12*mm; G=7*mm
colw=(W-2*M-G)/2

def section(title, entries):
    rows=[[Paragraph(code(u), st_cmd), Paragraph(escape(w), st_txt)] for u,w in entries]
    t=Table(rows, colWidths=[colw*0.56, colw*0.44])
    t.setStyle(TableStyle([
        ('VALIGN',(0,0),(-1,-1),'TOP'),
        ('LEFTPADDING',(0,0),(-1,-1),3),('RIGHTPADDING',(0,0),(-1,-1),3),
        ('TOPPADDING',(0,0),(-1,-1),3),('BOTTOMPADDING',(0,0),(-1,-1),3),
        ('ROWBACKGROUNDS',(0,0),(-1,-1),[colors.white, BAND]),
        ('LINEBELOW',(0,-1),(-1,-1),0.5,RULE),
    ]))
    return KeepTogether([Paragraph(escape(title), st_h), t, Spacer(1,3.5*mm)])

by_title=dict(sections)
titles=[s[0] for s in sections]
left=[titles[0], titles[1], titles[2], titles[5]]
right=[titles[3], titles[4], titles[6]]

extra_title='Exemplos'
examples=[
 ('add-task Pagar luz @casa','tarefa com contexto @casa'),
 ('add-event Prova | 2027-03-15','evento com data'),
 ('add-bday Ana | 05-03','aniversário (dia 3 de maio)'),
 ('add-note Ideias | comprar papel','nota com texto'),
 ('edit-task 3 Pagar água','renomeia a tarefa #3'),
 ('edit-event 2 | 2027-04-01','muda só a data do #2'),
 ('edit-note 4 | texto novo','muda só o texto da nota #4'),
 ('add-note Feira | - [ ] leite - [ ] pão','nota com checklist'),
 ('add-note Hoje | {{tasks:@casa}}','nota com as tarefas @casa'),
 ('edit (Enter)','traz o texto do item para corrigir'),
]

story=[]
for t in left: story.append(section(t, by_title[t]))
story.append(Paragraph('Os números <font name="Mono">#3</font> que aparecem na tela são os ids. '
  'Respostas começam com <font name="Mono">[OK]</font> ou <font name="Mono">[ERRO]</font> e aparecem no rodapé. '
  'Em <font name="Mono">edit-event</font>, a data segue o tipo: AAAA-MM-DD para evento, MM-DD para aniversário. '
  'Lado vazio do <font name="Mono">|</font> mantém o valor (em nota, texto vazio apaga o texto).', st_note))
story.append(FrameBreak())
for t in right: story.append(section(t, by_title[t]))
story.append(section(extra_title, examples))


def header(c, doc):
    c.saveState()
    c.setFillColor(INK); c.setFont('SansB', 17); c.drawString(M, H-M-5*mm, 'E-Agenda · comandos e teclas')
    c.setFillColor(MUTED); c.setFont('Sans', 9)
    c.drawString(M, H-M-11*mm, 'Digite no PC (tools/controle_pc.py) ou no teclado e aperte Enter. help abre esta ajuda na tela.')
    c.setStrokeColor(INK); c.setLineWidth(1.2); c.line(M, H-M-14*mm, W-M, H-M-14*mm)
    c.setFont('Sans', 7); c.setFillColor(MUTED)
    c.drawString(M, M-5*mm, 'Gerado de include/HelpText.h · dezembro de 2026')
    c.restoreState()

top=H-M-19*mm
frames=[Frame(M, M, colw, top-M, id='l', leftPadding=0, rightPadding=0, topPadding=0, bottomPadding=0),
        Frame(M+colw+G, M, colw, top-M, id='r', leftPadding=0, rightPadding=0, topPadding=0, bottomPadding=0)]
doc=BaseDocTemplate(sys.argv[2], pagesize=A4, leftMargin=M, rightMargin=M, topMargin=M, bottomMargin=M,
                    title='E-Agenda: comandos e teclas', author='E-Agenda')
doc.addPageTemplates([PageTemplate(id='p', frames=frames, onPage=header)])
doc.build(story)
