"""Independent Mutagen/FFmpeg validation of actual exporter output; no encoder code imported."""
from pathlib import Path
import hashlib,json,shutil,subprocess,sys,array,math
sys.stdout.reconfigure(encoding='utf-8')
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'out/qa/export-metadata-stems-083/python-deps'))
from mutagen.flac import FLAC
from mutagen.mp3 import MP3,BitrateMode

FFMPEG=Path(shutil.which('ffmpeg') or '').resolve()
FFPROBE=Path(shutil.which('ffprobe') or FFMPEG.with_name('ffprobe.exe' if sys.platform=='win32' else 'ffprobe'))
EXPECTED=dict(title='Grüße – 夜',artist='Künstler α',album='Überall / Album',album_artist='Albumkünstler β',date='2026-11-08',genre='Jazz',track_number='2/12',disc_number='1/2',composer='Komponist Ω',comment='Zeile 1\nZeile 2 – Kommentar',copyright='© 2026 OpenDAW QA',isrc='DEODA2600001')
FLAC_KEYS=dict(title='title',artist='artist',album='album',album_artist='albumartist',date='date',genre='genre',track_number='tracknumber',disc_number='discnumber',composer='composer',comment='comment',copyright='copyright',isrc='isrc')
ID3_KEYS=dict(title='TIT2',artist='TPE1',album='TALB',album_artist='TPE2',date='TDRC',genre='TCON',track_number='TRCK',disc_number='TPOS',composer='TCOM',comment='COMM',copyright='TCOP',isrc='TSRC')
WAV_KEYS=dict(title='title',artist='artist',album='album',date='date',genre='genre',track_number='track',comment='comment',copyright='copyright')

def latest(build,case):
    base=build/'tests'/('export-metadata-'+case)
    result=Path((base/'latest.txt').read_text(encoding='utf-8')).resolve()
    assert result.parent==base.resolve(),result
    return result

def probe(path):
    p=subprocess.run([str(FFPROBE),'-v','error','-show_format','-show_streams','-of','json',str(path)],stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=30,check=True)
    return json.loads(p.stdout.decode('utf-8'))

def pcm(path,rate=48000,channels=2,bits=24,seconds=2):
    p=subprocess.run([str(FFMPEG),'-v','error','-nostdin','-i',str(path),'-map','0:a:0','-vn','-t',str(seconds+0.25),'-acodec','pcm_s'+str(bits)+'le','-f','s'+str(bits)+'le','-'],stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=45,check=True)
    assert len(p.stdout)==round(rate*seconds)*channels*(bits//8),(path,len(p.stdout),rate,channels,bits,seconds)
    return p.stdout

def id3v23_frames(path):
    with path.open('rb') as src:
        header=src.read(10)
        assert header[:6]==b'ID3\x03\x00\x00'
        size=0
        for byte in header[6:]:
            assert byte<128,'Only the tag size is sync-safe'
            size=(size<<7)|byte
        tag=src.read(size)
        assert len(tag)==size and src.read(1)==b'\xff','Tag boundary precedes the first MPEG frame'
    frames={}
    offset=0
    while offset<size:
        frame_id=tag[offset:offset+4].decode('ascii')
        length=int.from_bytes(tag[offset+4:offset+8],'big')
        end=offset+10+length
        assert 0<length and end<=size and tag[offset+8:offset+10]==b'\0\0',(path,frame_id,length)
        assert frame_id not in frames
        frames[frame_id]=tag[offset+10:end]
        offset=end
    return frames

def cover_pixels(path, normalize=False):
    filters=['-vf', 'scale=600:600:force_original_aspect_ratio=decrease,pad=600:600:(ow-iw)/2:(oh-ih)/2'] if normalize else []
    image=subprocess.run([str(FFMPEG),'-v','error','-nostdin','-i',str(path),'-map','0:v:0',
        '-frames:v','1',*filters,'-pix_fmt','rgb24','-f','rawvideo','-'],capture_output=True,timeout=30,check=True)
    assert len(image.stdout)==600*600*3
    return image.stdout

def tags(path,expected,cover=None):
    info=probe(path);audio=next(s for s in info['streams'] if s['codec_type']=='audio')
    assert audio['channels']==2 and int(audio['sample_rate'])==48000
    if path.suffix=='.flac':
        f=FLAC(path)
        for key,value in expected.items():assert f[FLAC_KEYS[key]]==[value],(path,key,f.get(FLAC_KEYS[key]))
        assert len(f.pictures)==(1 if cover else 0)
        if cover:
            picture=f.pictures[0];assert picture.data==cover.read_bytes() and picture.type==3 and picture.width==128 and picture.height==96
            assert picture.mime==('image/png' if cover.suffix=='.png' else 'image/jpeg')
            assert picture.depth==(32 if cover.suffix=='.png' else 24)
    elif path.suffix=='.mp3':
        f=MP3(path)
        assert f.tags.version==(2,3,0)
        raw_frames=id3v23_frames(path)
        for name,key in [('TIT2','title'),('TCON','genre')]:
            value=raw_frames[name]
            assert value[:3]==b'\x01\xff\xfe' and value[1:].decode('utf-16')==expected[key]
        comment=raw_frames['COMM']
        assert comment[:10]==b'\x01XXX\xff\xfe\0\0\xff\xfe' and comment[8:].decode('utf-16')==expected['comment']
        assert raw_frames['TYER']==b'\x002026' and raw_frames['TDAT']==b'\x000811' and 'TDRC' not in raw_frames
        for key,value in expected.items():
            frames=f.tags.getall(ID3_KEYS[key]);assert len(frames)==1 and str(frames[0].text[0])==value,(path,key,frames)
        pictures=f.tags.getall('APIC');assert len(pictures)==(1 if cover else 0)
        if cover:
            assert pictures[0].type==3 and pictures[0].mime=='image/jpeg' and pictures[0].desc==''
            assert raw_frames['APIC']==b'\0image/jpeg\0\x03\0'+pictures[0].data
            picture=next(s for s in info['streams'] if s.get('disposition',{}).get('attached_pic'))
            assert (picture['codec_name'],picture['width'],picture['height'])==('mjpeg',600,600)
            # The PNG fixture has translucency and the exporter composites it over black.
            original=cover_pixels(cover,normalize=True)
            embedded=cover_pixels(path)
            error=sum(abs(a-b) for a,b in zip(original,embedded))/len(original)
            assert error < 22,(path,'Cover pixels differ from the source',error)
    else:
        actual=info['format'].get('tags',{})
        for key,tag in WAV_KEYS.items():assert actual.get(tag)==expected[key],(path,key,actual.get(tag))
        assert not any(s.get('disposition',{}).get('attached_pic') for s in info['streams'])
    return dict(file=str(path),codec=audio['codec_name'],sha256=hashlib.sha256(path.read_bytes()).hexdigest())

def main():
    assert len(sys.argv)==3,'case build-directory'
    mode=sys.argv[1];build=Path(sys.argv[2]).resolve();results=[]
    assert FFMPEG.is_file() and FFPROBE.is_file(),'Existing FFmpeg/ffprobe QA tools required; never used by runtime export'
    fixtures=ROOT/'tests/fixtures'
    if mode=='tags':
        directory=latest(build,'tags');reference=pcm(directory/'tags.wav')
        for ext in ['wav','flac','mp3']:
            path=directory/('tags.'+ext);results.append(tags(path,EXPECTED,fixtures/'metadata-cover.png'))
            decoded=pcm(path)
            if ext=='flac':assert decoded==reference,'Independent FLAC PCM exactly matches WAV'
            if ext!='wav':results.append(tags(directory/('jpeg.'+ext),EXPECTED,fixtures/'metadata-cover.jpg'))
        expected=EXPECTED|dict(title='T'*4000+'夜',comment='C'*16000+'\nGrüße – 夜')
        for ext in ['wav','flac','mp3']:results.append(tags(directory/('long.'+ext),expected,fixtures/'metadata-cover.png'))
    elif mode=='codecs':
        for case in ['flac16','flac24','flac_rates','flac_levels']:
            directory=latest(build,case)
            for path in directory.glob('*.flac'):
                f=FLAC(path);bits=f.info.bits_per_sample;rate=f.info.sample_rate
                a=pcm(path,rate=rate,bits=bits);b=pcm(path.with_suffix('.wav'),rate=rate,bits=bits);assert a==b
                assert hashlib.md5(a).hexdigest()==format(f.info.md5_signature,'032x'),'FLAC STREAMINFO MD5 matches independent decoder'
                results.append(dict(file=str(path),frames=f.info.total_samples,bits=bits,pcm_sha256=hashlib.sha256(a).hexdigest()))
        for case,vbr in [('mp3_cbr',False),('mp3_vbr',True),('mp3_gapless',False)]:
            for path in latest(build,case).glob('*.mp3'):
                f=MP3(path);rate=int(path.stem.split('-')[0]);quality=int(path.stem.split('-')[1]);assert f.info.bitrate_mode==(BitrateMode.VBR if vbr else BitrateMode.CBR)
                if not vbr:assert f.info.bitrate==quality*1000,(path,f.info.bitrate)
                assert abs(f.info.length-2)<1/rate
                decoded=pcm(path,rate=rate);assert any(decoded),'Decoded MP3 not silent'
                results.append(dict(file=str(path),bitrate=f.info.bitrate,mode=str(f.info.bitrate_mode),seconds=f.info.length,frames=len(decoded)//6))
    elif mode=='stems':
        directory=latest(build,'stems');files=sorted((directory/'stems').glob('*.wav'));assert len(files)==3
        values=[]
        for path in files:
            raw=pcm(path);data=[int.from_bytes(raw[i:i+3],'little',signed=True)/8388608 for i in range(0,len(raw),3)];assert sum(x*x for x in data)>1;values.append(data);results.append(dict(file=str(path),frames=len(raw)//6,sha256=hashlib.sha256(raw).hexdigest()))
        assert len({v['sha256'] for v in results})==3
        assert max(map(abs,values[1][:20000*2]))<1e-6 and max(map(abs,values[2][:40000*2]))<1e-6,'Leading silent intervals retained, never trimmed'
        for case in ['stem_unicode','stem_selection','stem_dry','stem_master','stem_mixer']:
            folder=latest(build,case)/'stems';paths=list(folder.glob('*.wav'));assert len(paths)==(2 if case=='stem_selection' else 3)
            for path in paths:pcm(path)
        for ext in ['flac','mp3']:
            folder=latest(build,'stems_formats')/('.'+ext);paths=list(folder.glob('*.'+ext));assert len(paths)==3
            for path in paths:pcm(path)
    elif mode=='snapshot':
        path=latest(build,'jobs')/'file.flac';assert FLAC(path)['title']==['Snapshot original'];results=[dict(file=str(path),immutable_metadata=True)]
    else:raise AssertionError(mode)
    output=build/'tests'/('independent-export-'+mode+'.json');output.write_text(json.dumps(dict(verified=True,case=mode,results=results),indent=2,ensure_ascii=False),encoding='utf-8')
    print('PASS independent export',mode,'files=',len(results),'report=',output)

if __name__=='__main__':main()
