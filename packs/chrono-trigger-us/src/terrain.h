#pragma once
// Each stair has two coordinate systems: screen pixels in CT's collision
// map, and shorter, horizontal treads in the orthographic set. Compensating
// for the rise keeps both landings registered with the native paths.
struct Ground {
    float top,end,steps;
    static Ground at(unsigned room,float x) {
        if(room==3&&x>=96 && x<=173)return {-237,-188,9};
        if(room==4&&x>=-13 && x<303){
            if(x>82&&x<188)return {110,190,12};
            return {110,158,8};
        }
        return {};
    }
    float level(float screenY)const{
        return steps==0?0:28.f*sat((end-screenY)/(end-top));
    }
    static V world(unsigned room,float x,float y) {
        float h=at(room,x).level(y);
        return mapPos(x,y+.76f*h,h);
    }
    float strength(float y)const {
        return steps==0?0:smooth(top+14,top+23,y)*(1-smooth(end-1,end+6,y));
    }
    float tread(float y)const {
        float t=top+28*.76f;
        float j=(y-t)*steps/(end-t);
        return 28.f*(1-sat(floorf(j)/steps));
    }
};
