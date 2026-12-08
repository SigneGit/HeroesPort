import {openSync,closeSync,fstatSync,readSync,writeSync,fsyncSync,unlinkSync} from 'node:fs';
const align=(n,a)=>Math.ceil(n/a)*a;
const mask=0x00fffffffffffe00n, copied=1n<<63n;
function requireThat(ok,message){if(!ok)throw Error(message);}
function read(fd,n,pos){const b=Buffer.alloc(n);let i=0;while(i<n){const r=readSync(fd,b,i,n-i,pos+i);if(!r)throw Error('Truncated QCOW2 image');i+=r;}return b;}
function write(fd,b,pos){let i=0;while(i<b.length){const n=writeSync(fd,b,i,b.length-i,pos+i);if(!n)throw Error('Short QCOW2 write');i+=n;}}
// Standard standalone, uncompressed 64 KiB QCOW2 images (Xemu default).
export class QcowDisk {
  constructor(path){this.fd=openSync(path,'r');try{
    this.stat=fstatSync(this.fd);const h=read(this.fd,104,0),v=h.readUInt32BE(4);
    requireThat(h.readUInt32BE(0)===0x514649fb && (v===2||v===3),'Not a supported QCOW2 image');
    requireThat(h.readBigUInt64BE(8)===0n && h.readUInt32BE(16)===0 && h.readUInt32BE(32)===0 && h.readUInt32BE(60)===0,'Backing files, encrypted images and internal snapshots are not supported');
    requireThat(h.readUInt32BE(20)===16,'Only standard 64 KiB QCOW2 clusters are supported');
    requireThat(v===2||(h.readBigUInt64BE(72)===0n&&h.readBigUInt64BE(88)===0n&&h.readUInt32BE(96)===4),'Unsupported QCOW2 features (dirty image, external data or extended tables)');
    this.cluster=65536;this.size=Number(h.readBigUInt64BE(24));this.map=new Map();this.overlay=new Map();
    requireThat(this.size>0&&this.size<=32*1024**3&&this.size%512===0,'Unsupported virtual disk size');
    const l1n=h.readUInt32BE(36),l1pos=Number(h.readBigUInt64BE(40)),needed=Math.ceil(this.size/(this.cluster*8192));
    requireThat(l1n>=needed&&l1n<=1024,'Invalid QCOW2 L1 table');
    const valid=p=>Number.isSafeInteger(p)&&p>=this.cluster&&p%this.cluster===0&&p+this.cluster<=this.stat.size;
    requireThat(valid(l1pos),'Invalid L1 offset');const l1=read(this.fd,l1n*8,l1pos);
    for(let i=0;i<needed;i++){const entry=l1.readBigUInt64BE(i*8);if(!entry)continue;const p=Number(entry&mask);requireThat((entry&~(mask|copied))===0n&&valid(p),'Invalid QCOW2 L2 offset');const l2=read(this.fd,this.cluster,p);
      for(let j=0;j<8192;j++){const index=i*8192+j;if(index*this.cluster>=this.size)break;const e=l2.readBigUInt64BE(j*8);if(!e)continue;requireThat((e&~(mask|copied|1n))===0n,'Compressed or unsupported QCOW2 cluster');const q=Number(e&mask);if(e&1n)continue;requireThat(valid(q),'Invalid QCOW2 data offset');this.map.set(index,q);}
    }
  }catch(e){this.close();throw e;}}
  close(){if(this.fd!==undefined){closeSync(this.fd);this.fd=undefined;}}
  unchanged(){const s=fstatSync(this.fd);requireThat(s.size===this.stat.size&&s.mtimeMs===this.stat.mtimeMs,'Source image changed during transfer; close Xemu and retry');}
  block(i){return this.overlay.get(i)??(this.map.has(i)?read(this.fd,this.cluster,this.map.get(i)):Buffer.alloc(this.cluster));}
  range(pos,n){requireThat(Number.isSafeInteger(pos)&&Number.isSafeInteger(n)&&pos>=0&&n>=0&&pos+n<=this.size,'Virtual disk read/write outside image');}
  read(pos,n){this.range(pos,n);const result=Buffer.alloc(n);for(let i=0;i<n;){const p=pos+i,k=Math.floor(p/this.cluster),off=p%this.cluster,len=Math.min(n-i,this.cluster-off);this.block(k).copy(result,i,off,off+len);i+=len;}return result;}
  write(pos,b){this.range(pos,b.length);for(let i=0;i<b.length;){const p=pos+i,k=Math.floor(p/this.cluster),off=p%this.cluster,len=Math.min(b.length-i,this.cluster-off);let block=this.overlay.get(k);if(!block){block=this.block(k);this.overlay.set(k,block);}b.copy(block,off,i,i+len);i+=len;}}
  // Construct a new standalone v3 image; never edit the input or overwrite a destination.
  export(path){this.unchanged();const c=this.cluster,keys=[...new Set([...this.map.keys(),...this.overlay.keys()])].sort((a,b)=>a-b),groups=[...new Set(keys.map(i=>Math.floor(i/8192)))];
    const l1n=Math.ceil(this.size/(c*8192)),l1clusters=Math.ceil(l1n*8/c);let refs=1;while(Math.ceil((2+l1clusters+groups.length+keys.length+refs)/(c/2))>refs)refs++;
    requireThat(refs<=c/8,'Image exceeds refcount capacity');
    const l1start=2+refs,tableStart=l1start+l1clusters,dataStart=tableStart+groups.length,total=dataStart+keys.length;
    const header=Buffer.alloc(c);header.writeUInt32BE(0x514649fb,0);header.writeUInt32BE(3,4);header.writeUInt32BE(16,20);header.writeBigUInt64BE(BigInt(this.size),24);header.writeUInt32BE(l1n,36);header.writeBigUInt64BE(BigInt(l1start*c),40);header.writeBigUInt64BE(BigInt(c),48);header.writeUInt32BE(1,56);header.writeUInt32BE(4,96);header.writeUInt32BE(104,100);
    const fd=openSync(path,'wx');let ok=false;try{
      write(fd,header,0);const rt=Buffer.alloc(c);for(let i=0;i<refs;i++){rt.writeBigUInt64BE(BigInt((2+i)*c),8*i);const block=Buffer.alloc(c);for(let j=0;j<c/2&&i*c/2+j<total;j++)block.writeUInt16BE(1,j*2);write(fd,block,(2+i)*c);}write(fd,rt,c);
      const l1=Buffer.alloc(l1clusters*c),tables=new Map();groups.forEach((g,i)=>{l1.writeBigUInt64BE(copied|BigInt((tableStart+i)*c),g*8);tables.set(g,Buffer.alloc(c));});write(fd,l1,l1start*c);
      keys.forEach((k,i)=>{const p=(dataStart+i)*c;tables.get(Math.floor(k/8192)).writeBigUInt64BE(copied|BigInt(p),(k%8192)*8);write(fd,this.block(k),p);});groups.forEach((g,i)=>write(fd,tables.get(g),(tableStart+i)*c));this.unchanged();fsyncSync(fd);ok=true;
    }finally{closeSync(fd);if(!ok)unlinkSync(path);}}
}
