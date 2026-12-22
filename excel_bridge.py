"""Local XLSX conversion for the C++ desktop inventory."""
import datetime
import os
import sys
import tempfile
from pathlib import Path
from zipfile import ZipFile

import defusedxml
from openpyxl import Workbook, load_workbook

FIELDS = ['id','name','category','price_fen','stock','warning_stock','expiry','deleted']
LABELS = ['商品编号','商品名称','类别','单价（分）','库存','预警库存','到期日','已删除']


def export_sheet(source, target):
    book = Workbook()
    sheet = book.active
    sheet.title = '商品库存'
    sheet.freeze_panes = 'A2'
    sheet.append(LABELS)
    for column in 'ABCDEFGH':
        sheet.column_dimensions[column].width = 20
    with source.open(encoding='utf-8-sig') as stream:
        if next(stream).strip().split('\t') not in (FIELDS,FIELDS[:6]): raise ValueError('header')
        for index,line in enumerate(stream,2):
            row = line.rstrip('\r\n').split('\t')
            if len(row)==6: row.extend(['','0'])
            for pos in (3,4,5,7):
                row[pos] = int(row[pos])
            if any(len(str(v))>32767 for v in row):
                raise ValueError('cell too long')
            sheet.append(row)
            for pos in (1,2,3,7):
                sheet.cell(index,pos).data_type = 's'
    sheet.auto_filter.ref = sheet.dimensions
    with tempfile.NamedTemporaryFile(dir=target.parent,delete=False) as temp:
        name = Path(temp.name)
    try:
        book.save(name)
        os.replace(name,target)
    finally:
        name.unlink(missing_ok=True)


def import_sheet(source, target):
    with ZipFile(source) as archive:
        if sum(z.file_size for z in archive.infolist()) > 128*1024*1024:
            raise ValueError('large workbook')
    book = load_workbook(source,read_only=True)
    try:
        rows = book.active.iter_rows()
        names = [cell.value for cell in next(rows)]
        if names not in (LABELS,FIELDS,LABELS[:6],FIELDS[:6]):
            raise ValueError('header')
        with target.open('w',encoding='utf8') as stream:
            print(*FIELDS,sep='\t',file=stream)
            for cells in rows:
                if any(cell.data_type in ('f','e') for cell in cells):
                    raise ValueError('formula or error')
                row = ['' if c.value is None else str(c.value) for c in cells]
                if not any(row):
                    continue
                if len(row)==6:
                    row.extend(['','0'])
                elif isinstance(cells[6].value,datetime.datetime):
                    row[6]=cells[6].value.date().isoformat()
                row[7]=row[7] or '0'
                if any(ch in value for value in row for ch in '\t\r\n\0'):
                    raise ValueError('delimiter')
                print(*row,sep='\t',file=stream)
    finally:
        book.close()


if __name__=='__main__':
    mode,tsv,xlsx=sys.argv[1:]
    if Path(xlsx).suffix.lower()!='.xlsx':
        raise ValueError('extension')
    if mode=='export':
        export_sheet(Path(tsv),Path(xlsx))
    elif mode=='import':
        import_sheet(Path(xlsx),Path(tsv))
