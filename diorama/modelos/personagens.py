"""Escultura articulada para o motor. Coordenadas do esqueleto em pose de descanso.
A hierarquia usa vazios com a origem na junta, mantendo peças e materiais editáveis.
"""
from objetos import *
class Rig:
    def __init__(self,id,name,x,y,yaw=0):
        self.id=id
        self.name=name
        section('10 / '+name)
        self.root=group(name+' | Posição',P(x,y),yaw)
        self.root['pessoa']=id
        G.actor=id
        G.roots[G.room,id]=self.root
        self.piv={-1:V((0,0,0))}
        self.bones={-1:self.root}
        self.start=len(G.parts.get(G.room,[]))
    def add(self,id,pid,title,v):
        origin=V(v)
        name=self.name+' | '+title
        b=group(name,origin-self.piv[pid]);b.parent=self.bones[pid]
        b.empty_display_size=.13;b.empty_display_type='SPHERE'
        b['controle']=self.id+id
        self.bones[id]=b;self.piv[id]=origin
        G.pivot[self.id+id]=(self.id+pid if pid!=-1 else 0,*origin)
        self.use(id)
    def use(self,id):
        use(self.bones[id],self.id+id)
    def finish(self):
        # Apply the illustration's different ratios to the rest pose AND
        # rotation centres. Feet stay at zero. Parenting remains editable.
        transforms={};at={-1:V((0,0,0))}
        for i,b in self.bones.items():
            if i<0:continue
            parent=G.pivot[self.id+i][0]
            s=M.Identity(4)
            if self.id in (1,17):
                leg,chest,head=(1.51,1.34,.846) if self.id==1 else (1.45,1.38,.902)
                if i in (2,3,15) or self.id+i>=59:
                    rise=(leg-chest)*12.43+(chest-head)*22.26
                    s=M.Translation((0,0,rise*S))@M.Diagonal((head,head,head,1))
                elif i in (1,4,5,6,7,14):
                    s=M.Translation((0,0,(leg-chest)*12.43*S))@M.Diagonal((1,1,chest,1))
                else:s=M.Diagonal((1,1,leg,1))
            q=s@U(self.piv[i])
            at[i]=q;transforms[i]=M.Translation(-q)@s
            if self.id==1 and i in (2,3,15,58,59,60):
                # Trim the silhouette about the nape without moving the
                # rest pivots, eyelids, mouth or feet of the animation.
                centre=U((0,0,35.64))
                trim=M.Rotation(radians(6.913),4,'X')@M.Diagonal((.909,.931,.933,1.))
                transforms[i]=M.Translation(centre-q+U((0,-.08,.236)))@trim@M.Translation(-centre)@s
            elif self.id==17 and i in (2,3,15,45,46):
                centre=U((0,0,35.02))
                trim=M.Rotation(radians(4.34),4,'X')@M.Diagonal((.897,.903,.946,1.))
                transforms[i]=M.Translation(centre-q+U((0,-.033,.216)))@trim@M.Translation(-centre)@s
            b.location=q-at[parent-self.id if parent else -1]
            G.pivot[self.id+i]=(parent,*(q/S))
        for ob in G.parts[G.room][self.start:]:
            k=ob['joint']-self.id
            ob.matrix_parent_inverse=transforms[k]
        use();G.actor=0
    def humanoid(self,mom=False):
        self.add(0,-1,'Quadril',(0,0,11.45))
        self.add(1,0,'Peito',(0,0,12.43))
        self.add(2,1,'Cabeça',(0,0,22.26))
        self.add(3,2,'Olhos',(0,-6.64,27.25))
        for i,s in enumerate([-1,1]):
            label=' D' if s<0 else ' E'
            self.add(4+i,1,'Ombro'+label,(s*4.87,0,19.71))
            self.add(6+i,4+i,'Cotovelo'+label,(s*6.19,-.31,15.06))
            self.add(8+i,0,'Coxa'+label,(s*2.67,0,11.39))
            self.add(10+i,8+i,'Joelho'+label,(s*2.78,-.16,6.61))
            self.add(12+i,10+i,'Tornozelo'+label,(s*2.83,0,2.69))
        self.add(14,1,'Laço' if mom else 'Lenço',(-1.66,-4.14,19.07) if not mom else (0,3.91,13.29))
        self.add(15,2,'Pálpebras',(0,-6.64,27.25))
        mouth=(62 if mom else 59)-self.id
        self.add(mouth,2,'Boca • repouso',(0,-6.7,23.8))
        self.add(mouth+1,2,'Boca • fala' if mom else 'Boca • bocejo',(0,-6.7,23.8))
        if not mom:self.add(60,2,'Faixa • caudas',(-2.8,8.75,28.34))
        self.use(0)


from traje import crono
from gina import mae

def elenco(room):
    lower=room==2
    crono(Rig(1,'Crono',196 if lower else 138,108 if lower else 124,-22 if lower else -8))
    mae(Rig(17,'Gina',89 if lower else 135,89 if lower else 94,156 if lower else -17))
    from gato import gato
    gato(Rig(33,'Gato',173 if lower else 118,158 if lower else 111,-24 if lower else 42))
