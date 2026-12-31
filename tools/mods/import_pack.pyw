# SPDX-License-Identifier: GPL-2.0-or-later
"""Desktop front end for the one-time converter. Leaves game files alone."""
import os
from pathlib import Path
import subprocess
import sys
import tkinter as tk
from tkinter import filedialog, messagebox, ttk


def main():
    win=tk.Tk()
    win.title("Zelda 3DS Recompiled  •  Pack converter")
    win.resizable(False,False)
    panel=ttk.Frame(win,padding=22)
    panel.pack(fill='both',expand=True)
    title=tk.StringVar(value='OOT3D')
    limit=tk.StringVar(value='2048')
    path=tk.StringVar()
    data=tk.StringVar()
    def installed(*_):
        root=Path(os.environ.get('LOCALAPPDATA',str(Path.home())))/'Recompiled'/title.get()/'data'
        data.set(str(root) if root.is_dir() else '')
    title.trace_add('write',installed)
    installed()
    ttk.Label(panel,text="Convert a 3DS texture pack or RomFS mod",font=('Segoe UI',14,'bold')).grid(
        row=0,column=0,columnspan=4,sticky='w',pady=(0,14))
    for i,(name,game) in enumerate([('Ocarina of Time 3D','OOT3D'),("Majora’s Mask 3D",'MM3D')]):
        ttk.Radiobutton(panel,text=name,variable=title,value=game).grid(row=1,column=i*2,columnspan=2,sticky='w')
    def pick(var,archive=False):
        result=(filedialog.askopenfilename(filetypes=[('ZIP archive','*.zip')]) if archive
                else filedialog.askdirectory(mustexist=True))
        if result:var.set(result)
    for row,name,var in [(2,'Prepared game data',data),(4,'Pack to convert',path)]:
        ttk.Label(panel,text=name).grid(row=row,column=0,columnspan=4,sticky='w',pady=(14,4))
        ttk.Entry(panel,textvariable=var,width=51).grid(row=row+1,column=0,columnspan=2,sticky='ew')
        ttk.Button(panel,text='Folder…',command=lambda v=var:pick(v)).grid(row=row+1,column=2,padx=5)
    ttk.Button(panel,text='ZIP…',command=lambda:pick(path,True)).grid(row=5,column=3)
    for i,(text,value) in enumerate([('Up to 2048 px','2048'),('Up to 1024 px  ·  smaller files','1024')]):
        ttk.Radiobutton(panel,text=text,variable=limit,value=value).grid(row=6,column=i*2,columnspan=2,sticky='w',pady=14)
    status=ttk.Label(panel,text="Choose a new output folder when prompted.",wraplength=495)
    status.grid(row=7,column=0,columnspan=4,sticky='w')
    progress=ttk.Progressbar(panel,mode='indeterminate')
    progress.grid(row=8,column=0,columnspan=4,sticky='ew',pady=10)
    def convert():
        if not data.get() or not path.get():
            messagebox.showerror("Missing folders","Select the local game data and the pack to convert.")
            return
        dest=filedialog.asksaveasfilename(title='Name the new folder for your converted packs',
                    confirmoverwrite=False,initialfile=title.get()+'-Converted')
        if not dest:return
        if Path(dest).exists():
            messagebox.showerror("Folder already exists","Choose a new folder name. Existing files will be left alone.")
            return
        try:
            proc=subprocess.Popen([sys.executable,str(Path(__file__).with_name('zmod.py')),
                    'oot' if title.get()=='OOT3D' else 'mm',data.get(),'import',path.get(),dest,
                    '--max-size',limit.get()],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,
                    creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))
        except OSError as err:
            messagebox.showerror('Unable to start conversion',str(err))
            return
        button.state(['disabled'])
        progress.start()
        status.configure(text='Matching textures and converting files. Large packs can take several minutes.')
        win.protocol('WM_DELETE_WINDOW',lambda:messagebox.showinfo("Converting","Please wait for the current import to finish."))
        def poll():
            if proc.poll() is None:
                win.after(250,poll)
                return
            progress.stop()
            button.state(['!disabled'])
            win.protocol('WM_DELETE_WINDOW',win.destroy)
            log=proc.communicate()[0].decode(errors='replace').strip()
            if proc.returncode:
                status.configure(text='Conversion stopped.')
                messagebox.showerror('Check your pack or Python dependencies',log[-800:] or 'Conversion failed.')
            else:
                status.configure(text=log+'\nInstall every .zmod part and review conversion.txt.')
            if os.name=='nt' and (Path(dest)/'conversion.txt').is_file():
                os.startfile(dest)
        poll()
    button=ttk.Button(panel,text='Convert…',command=convert)
    button.grid(row=9,column=0,columnspan=4,sticky='ew')
    win.mainloop()


if __name__=='__main__':
    main()
