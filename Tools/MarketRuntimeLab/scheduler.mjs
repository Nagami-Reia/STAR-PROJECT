const priority={world:0,expire:1,review:2,npc:3,archive:4};
const before=(a,b)=>a.at-b.at||(priority[a.kind]-priority[b.kind])||a.seq-b.seq;

export class Scheduler {
    #heap=[];
    get size(){return this.#heap.length}
    peek(){return this.#heap[0]}
    push(event){
        const h=this.#heap;
        let i=h.push(event)-1;
        while(i>0){
            const p=(i-1)>>1;
            if(before(h[p],event)<=0)break;
            h[i]=h[p];
            i=p;
        }
        h[i]=event;
    }
    pop(){
        const h=this.#heap, root=h[0], last=h.pop();
        if(!h.length)return root;
        let i=0;
        while(2*i+1<h.length){
            let child=2*i+1;
            if(child+1<h.length&&before(h[child+1],h[child])<0)child++;
            if(before(last,h[child])<=0)break;
            h[i]=h[child];
            i=child;
        }
        h[i]=last;
        return root;
    }
    snapshot(){return structuredClone(this.#heap)}
}
