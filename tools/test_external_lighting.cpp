#include "../src/GakuStagePlugin.cpp"
#include <cassert>
#include <iostream>
int main(){
    GakuStage::external::Show::Lighting light;
    GakuMotion::jsonlite::Value doc;
    std::string err;
    auto load=[&](const std::string& json){
        return GakuMotion::jsonlite::ParseText(json.c_str(),doc,err) && light.Load(doc);
    };
    const auto original=light.Json();
    assert(load(original) && original==light.Json());
    light.grade=true; light.color=0x112233; light.strength=125; light.ambient=155;
    auto saved=light.Json();
    assert(load(saved) && saved==light.Json() && light.GradeStrength()==125 && light.FollowStrength()==155);
    light.fixed=true;
    assert(!light.FollowStrength() && light.GradeStrength()==125);
    light.fixed=false; light.follow=false;
    assert(!light.FollowStrength() && light.ambient==155);
    light.follow=true;
    assert(light.FollowStrength()==155);
    light.ambient=201;
    assert(!load(light.Json()));
    assert(load(original.substr(0,original.find(",\"grade\""))+"}") && light.Json()==original);
    std::cout<<"PASS external lighting"<<std::endl;
}
