// Stable, velocity-preserving 2D spring. Pure function for deterministic checks.
(function(root){
function advance(position,velocity,target,dt){
 const steps=Math.max(1,Math.ceil(dt/.008)),step=dt/steps;
 let [x,y]=position,[vx,vy]=velocity;
 for(let i=0;i<steps;i++){vx+=(520*(target[0]-x)-40*vx)*step;vy+=(520*(target[1]-y)-40*vy)*step;x+=vx*step;y+=vy*step}
 return{position:[x,y],velocity:[vx,vy]};
}
if(typeof module==='object'&&module.exports)module.exports=advance;else root.advanceGlassSpring=advance;
})(typeof window==='object'?window:this);
