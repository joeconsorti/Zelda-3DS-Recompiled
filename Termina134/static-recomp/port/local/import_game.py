# SPDX-License-Identifier: GPL-2.0-or-later
"""US Rev 1 private first-run preparation. Input is a local plaintext cartridge."""
import ctypes as ct
from hashlib import sha256
from pathlib import Path
import struct
from cartridge import application, romfs_extent, check
from prepare_assets import prepare as pack
from mm_geometry import compile_scene

def validate(source):
    title,base,length,image=application(source)
    check((title,base,length)==(0x4000000125500,0x100000,5361588),'unsupported title')
    check(sha256(image).hexdigest()=='6eec27b1827eab2c87744ac38066d569ffe6fe75790b1eb3300bd91f5099038d','unsupported revision')
    offset,size=romfs_extent(source)
    check(size==645334272,'unexpected RomFS size')
    digest=sha256()
    with source.open('rb') as stream:
        stream.seek(offset)
        while size:
            block=stream.read(min(size,1048576))
            check(bool(block),'truncated RomFS')
            digest.update(block)
            size-=len(block)
    check(digest.hexdigest()=='9d05c3b2ddd40c928a6191fd7538352bbb9dcfa5bc9074d20b67211c3c00dcfc','incorrect RomFS')
    return image

def compile_native(folder,image,library):
    import zipfile
    from local_thumb import compile_thumb
    with zipfile.ZipFile(__loader__.archive) as archive:
        dispatch=archive.read('dispatch.dat')
        text=compile_thumb(image,dispatch,archive.read('sites.dat'))
    check(sha256(text).hexdigest()=='dd7371468003becf50d0128c5381452af0ae83550a7875ff794efbb442820103','compiler input mismatch')
    compiler=ct.CDLL(str(library)).compileMM
    compiler.argtypes=[ct.c_char_p,ct.c_char_p,ct.c_size_t]
    compiler.restype=ct.c_int
    check(compiler(bytes(folder),bytes(text),len(text))==1,'native compilation failed')
    (folder/'initial.bin').write_bytes(image)
    (folder/'thumb.txt').write_bytes(dispatch)
    for name,key in [('entries.bin','06a9cd3718e8ca8b3bde2af702480d116e1cf78159d9dd5e73911dfcdfb67bad'),
                     ('arm64.bin','e1ecb4337624ab4981dc96a25746d3fac81775808e4c6a338cbcb785c76781bc'),
                     ('thumb.txt','4e7f6b83da3810c903e34360a88ad442b6022b56793e66aaeacd868431046366')]:
        check(sha256((folder/name).read_bytes()).hexdigest()==key,'compiled '+name+' mismatch')

def decoders(library):
    from array import array
    from assets import MAX_FILE
    lib=ct.CDLL(str(library))
    buf=[ct.c_void_p,ct.c_size_t]
    lib.unpackMM.argtypes=buf*2
    lib.decodeMM.argtypes=buf*3

    def unpack(raw):
        if not raw.startswith(b'LzS\1'):
            return raw
        check(len(raw)>=16,'short LzS header')
        size,packed=struct.unpack_from('<II',raw,8)
        check(packed==len(raw)-16 and size<=min(MAX_FILE,packed*9),'invalid LzS size')
        result=bytearray(size)
        check(lib.unpackMM(raw[16:],packed,(ct.c_ubyte*size).from_buffer(result),size),'bad LzS data')
        return result

    def audio(data,state,frames):
        pcm=array('h',[0])*frames
        check(lib.decodeMM(bytes(data),len(data),bytes(state),len(state),pcm.buffer_info()[0],frames),
              'bad DSP packet')
        return pcm
    return unpack,audio

def prepare(directory,library):
    folder=Path(directory)
    source=folder/'source.cci'
    step=folder/'step.txt'
    previous=folder/'previous.bin'
    if previous.is_file():
        step.write_text('Updating game code')
        image=previous.read_bytes()
        check(sha256(image).hexdigest()=='6eec27b1827eab2c87744ac38066d569ffe6fe75790b1eb3300bd91f5099038d','unsupported previous revision')
        compile_native(folder,image,library)
        previous.unlink()
        step.unlink()
        return
    step.write_text('Checking cartridge')
    image=validate(source)
    step.write_text('Compiling game')
    compile_native(folder,image,library)
    step.write_text('Preparing assets')
    count,_=pack(source,image,folder/'pack',*decoders(library))
    check(count==6388 and (folder/'pack').stat().st_size==1784566064,'incomplete asset conversion')
    step.write_text('Preparing graphics')
    summary=compile_scene(folder/'pack',folder,library)
    check(summary['bytes']==610496264,'incorrect scene size')
    (folder/'mm_meadow.inc').unlink()
    step.unlink()
