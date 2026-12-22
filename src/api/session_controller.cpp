#include "session_controller.hpp"

namespace lfc::desktop {
bool SessionController::refresh(const lfc::api::Scope& scope,std::string_view proof,std::int64_t now){
    clear();
    try{
        if(workspace_.state()!=presentation::Lifecycle::active)return false;
        context_=lfc::api::fetch_session(transport_,scope,proof,now);
        workspace_.set_verified_availability(true);
        return true;
    }catch(...){clear();return false;}
}
void SessionController::clear() noexcept{
    context_.reset();
    try{workspace_.set_verified_availability(false);}catch(...){}
}
bool SessionController::current(std::int64_t now){
    if(!context_||!context_->active(now)||workspace_.state()!=presentation::Lifecycle::active){clear();return false;}
    return true;
}
}
