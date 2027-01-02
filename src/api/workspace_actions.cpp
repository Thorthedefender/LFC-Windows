#include "workspace_actions.hpp"
#include <charconv>
#include <stdexcept>
namespace lfc::api {
namespace {
using K=InputKind;
InputField t(const char* n){return {n,K::text};}InputField i(const char* n){return {n,K::integer};}
InputField b(const char* n){return {n,K::boolean};}InputField s(const char* n){return {n,K::secret};}
bool canonical_reference(std::string_view v){
    if(v.size()!=36||v[14]!='4'||std::string_view("89ab").find(v[19])==std::string_view::npos)return false;
    for(std::size_t i=0;i<v.size();++i)if((i==8||i==13||i==18||i==23)?v[i]!='-':std::string_view("0123456789abcdef").find(v[i])==std::string_view::npos)return false;
    return true;
}
}
const std::vector<WorkspaceAction>& actions(){
    static const std::vector<WorkspaceAction> registry={
        {"Staff directory","directory","staff.membership.read",{},false},
        {"Shift list","shifts","staff.shift.read",{},false},
        {"Create shift","shift-create","staff.shift.manage",{t("shift_id"),t("department"),t("name"),t("starts"),t("ends"),i("capacity")},false},
        {"Assign shift","shift-assign","staff.shift.manage",{t("shift"),t("member")},false},
        {"Apply for shift","shift-apply","staff.shift.read",{t("shift")},false},
        {"Reviewed staff role roster","hr-role-roster","staff.membership.grant",{},false},
        {"Preview ordinary staff role","hr-role-preview","staff.membership.grant",{t("membership_id"),t("role")},false},
        {"Request reviewed staff role change","hr-role-request","staff.membership.grant",{t("membership_id"),t("role"),t("review")},false},
        {"Review pending or approved role request","hr-role-review","staff.membership.grant",{t("request_id")},false},
        {"Approve reviewed staff role change","hr-role-approve","staff.membership.grant",{t("request_id"),t("review")},false},
        {"Commit independently approved staff role change","hr-role-commit","staff.membership.grant",{t("request_id"),t("review")},false},
        {"Primary department affiliation roster","hr-department-roster","staff.shift.manage",{},false},
        {"Preview primary department","hr-department-preview","staff.shift.manage",{t("membership_id"),t("department_id")},false},
        {"Confirm primary department","hr-department-confirm","staff.shift.manage",{t("membership_id"),t("department_id"),t("review")},false},
        {"Assigned shift attendance roster","hr-attendance-roster","staff.shift.manage",{t("shift_id")},false},
        {"Review attendance transition","hr-attendance-transition","staff.shift.manage",{t("shift_id"),t("membership_id"),t("review"),t("target")},false},
        {"HR personnel and volunteer roster","hr-roster","staff.shift.manage",{},false},
        {"Set personnel display label","hr-personnel-label","staff.shift.manage",{t("membership_id"),i("revision"),t("display_name")},false},
        {"Review current volunteer request","hr-shift-review","staff.shift.manage",{t("request_id"),t("review"),b("approve")},false},
        {"Operational dashboard","logistics:dashboard","staff.shift.read",{},false},
        {"Create task","logistics:task-create","staff.shift.manage",{t("task"),t("dept"),t("assignee"),t("title")},false},
        {"Advance task","logistics:task-advance","staff.shift.read",{t("task"),i("expected"),t("target")},false},
        {"Create inventory item","logistics:item-create","staff.inventory.manage",{t("item"),t("dept"),t("name"),i("amount")},false},
        {"Check out equipment","logistics:equipment-checkout","staff.inventory.manage",{t("loan"),t("item"),t("membership"),i("amount")},false},
        {"Return equipment","logistics:equipment-return","staff.inventory.manage",{t("loan")},false},
        {"Publish internal notice","logistics:announcement-publish","staff.shift.manage",{t("announcement"),t("title"),t("body")},false},
        {"Retract internal notice","logistics:announcement-retract","staff.shift.manage",{t("announcement")},false},
        {"Program administration","program-admin","staff.program.manage",{},false},
        {"Create room","room-create","staff.program.manage",{t("room_id"),t("name"),i("capacity")},false},
        {"Submit panel","panel-apply","staff.shift.read",{t("application"),t("title"),t("description"),i("minutes")},false},
        {"Review panel","panel-review","staff.program.manage",{t("application"),b("approve")},false},
        {"Schedule panel","panel-schedule","staff.program.manage",{t("item_id"),t("application"),t("room"),t("starts"),t("ends")},false},
        {"Publish panel","panel-publish","staff.program.manage",{t("item_id"),i("revision")},false},
        {"Cancel panel","panel-cancel","staff.program.manage",{t("item_id"),i("revision")},false},
        {"Vendor administration","vendor-admin","staff.vendor.manage",{},false},
        {"Create vendor pool","vendor-pool","staff.vendor.manage",{t("pool"),t("name"),i("capacity"),i("fee")},false},
        {"Apply for vendor","vendor-apply","staff.shift.read",{t("application"),t("pool"),t("name"),t("kind"),i("booths")},false},
        {"Review vendor","vendor-review","staff.vendor.manage",{t("application"),b("approve")},false},
        {"Publish approved vendor","vendor-publish","staff.vendor.manage",{t("application")},false},
        {"Cancel vendor","vendor-cancel","staff.vendor.manage",{t("application")},false},
        {"Check vendor settlement eligibility","vendor-verify","staff.vendor.manage",{t("application")},true},
        {"Lookup attendee","desk:lookup","reg.attendee.lookup",{t("resource_id"),t("operation_id")},true},
        {"Adjust registration name","desk:adjust","reg.registration.manage",{t("resource_id"),t("display_name"),i("expected_revision"),t("operation_id")},true},
        {"Cancel pending order","desk:cancel-pending","reg.registration.manage",{t("resource_id"),t("operation_id")},true},
        {"Check in scanned badge","desk:checkin","reg.badge.checkin",{t("resource_id"),s("credential"),t("operation_id")},true},
        {"Reissue badge for print","desk:reissue","reg.badge.reprint",{t("resource_id"),t("request_id"),t("operation_id")},true},
        {"Privacy review queue","privacy-queue","reg.registration.manage",{t("operation_id")},true},
        {"Record privacy recommendation","desk:privacy-review","reg.registration.manage",{t("resource_id"),t("decision"),t("operation_id")},true},
        {"Current reconciliation","finance","reg.finance.read",{},true},
        {"Request synthetic refund","desk:refund-request","reg.refund.request",{t("resource_id"),t("payment_id"),i("amount_minor"),t("operation_id")},true},
        {"Approve synthetic refund","desk:refund-approve","reg.refund.execute",{t("resource_id"),t("operation_id")},true},
        {"Execute approved synthetic refund","desk:refund-execute","reg.refund.execute",{t("resource_id"),t("operation_id")},true},
        {"Request synthetic roster export","desk:export-request","reg.export.private",{t("resource_id"),t("operation_id")},true},
        {"Approve synthetic roster export","desk:export-approve","reg.export.private",{t("resource_id"),t("operation_id")},true},
        {"Read approved one-time roster","desk:export","reg.export.private",{t("resource_id"),t("operation_id")},true},
        {"Submit safety incident","incident-report","",{t("incident"),t("severity"),t("summary"),t("detail")},false},
        {"Restricted incident queue","incident-queue","staff.incident.read",{i("limit")},false},
        {"Read restricted incident","incident-read","staff.incident.read",{t("incident")},false},
        {"Transition safety incident","incident-transition","staff.incident.manage",{t("incident"),i("revision"),t("target")},false},
        {"Publish event","event-publish","staff.event.publish",{i("revision")},false},
        {"HR identity administration","hr-identity-roster","",{},false},
        {"Request named staff invitation","hr-invite-request","staff.membership.grant",{t("subject"),t("display_name"),t("role"),i("expires")},false},
        {"Approve named invitation","hr-invite-approve","staff.membership.grant",{t("request_id"),t("review")},false},
        {"Issue reviewed invitation","hr-invite-issue","staff.membership.grant",{t("request_id"),t("review")},false},
        {"Review personnel offboarding","hr-offboard","staff.membership.revoke",{t("membership_id"),t("review")},false}
    };return registry;
}
std::string_view workspace_category(std::string_view command){
    if(command=="shifts"||command.starts_with("shift-"))return "Shifts";
    if(command.starts_with("logistics:"))return "Workboard and inventory";
    if(command=="program-admin"||command=="room-create"||command.starts_with("panel-"))return "Program and rooms";
    if(command.starts_with("vendor-"))return "Vendor applications";
    if(command=="finance"||command=="privacy-queue"||command.starts_with("desk:privacy-")||command.starts_with("desk:refund-")||command.starts_with("desk:export-"))return "Finance and privacy";
    if(command.starts_with("desk:"))return "Registration desk";
    if(command.starts_with("incident-"))return "Safety";
    if(command.starts_with("hr-")||command=="directory"||command=="event-publish"||command=="offboard"||command.starts_with("invite-"))return "Personnel and event";
    throw std::invalid_argument("Unregistered staff workspace command");
}
bool allowed(const WorkspaceAction& action,const Context& c){if(action.command.starts_with("hr-")&&!c.hints.contains("staff.membership.read"))return false;if(action.command.starts_with("hr-role-")&&(!c.hints.contains("staff.membership.grant")||!c.hints.contains("staff.membership.revoke")))return false;if(action.command.starts_with("hr-attendance-")&&!c.hints.contains("staff.shift.read"))return false;if(action.command=="hr-identity-roster")return c.hints.contains("staff.membership.grant")||c.hints.contains("staff.membership.revoke");return action.permission.empty()||c.hints.contains(action.permission);}
Object parse_fields(const WorkspaceAction& a,const std::vector<std::string>& values){
    if(values.size()!=a.fields.size())throw std::invalid_argument("Invalid fields");
    Object result;for(std::size_t idx=0;idx<values.size();++idx){
        const auto& f=a.fields[idx];const auto& value=values[idx];if(value.empty()||value.size()>4096)throw std::invalid_argument("Missing or oversized field");
        if(f.kind==K::integer){
            std::int64_t n=0;auto r=std::from_chars(value.data(),value.data()+value.size(),n);
            if(r.ec!=std::errc{}||r.ptr!=value.data()+value.size()||n<0||n>9007199254740991LL)throw std::invalid_argument("Invalid integer");
            result.emplace(f.name,Json{n});
        }else if(f.kind==K::boolean){
            if(value!="true"&&value!="false")throw std::invalid_argument("Use true or false");
            result.emplace(f.name,Json{value=="true"});
        }else result.emplace(f.name,Json{value});
    }return result;
}
namespace {
void render(const Json& value,std::string& out,int depth,std::size_t limit){
    if(out.size()>=limit||depth>7)return;
    std::string indent(static_cast<std::size_t>(depth*2),' ');
    if(auto o=std::get_if<Object>(&value.value)){for(const auto& [k,v]:*o){if(out.size()>=limit)break;out+=indent+k+": ";if(std::holds_alternative<Object>(v.value)||std::holds_alternative<Array>(v.value))out+="\r\n";render(v,out,depth+1,limit);}}
    else if(auto a=std::get_if<Array>(&value.value)){if(a->empty())out+="(none)\r\n";for(const auto& v:*a){if(out.size()>=limit)break;out+=indent+"- ";if(std::holds_alternative<Object>(v.value))out+="\r\n";render(v,out,depth+1,limit);}}
    else if(auto s=std::get_if<std::string>(&value.value))out+=s->substr(0,4096)+"\r\n";
    else out+=encode_json(value)+"\r\n";
}
}
std::string present(const Json& v,std::size_t limit){std::string out;render(v,out,0,limit);if(out.size()>limit)out.resize(limit);return out;}
Json WorkspaceActions::invoke(const WorkspaceAction& a,const Object& fields,DeskProof p){
    if(a.reg&&p.reg.empty())throw std::invalid_argument("Reg proof required");
    if(a.command=="incident-queue"){
        if(fields.size()!=1)throw std::invalid_argument("Invalid safety queue fields");
        auto limit=fields.at("limit").as<std::int64_t>();
        if(limit<1||limit>100)throw std::invalid_argument("Invalid safety queue limit");
        auto reply=console_.invoke(scope_,a.command,fields,p.staff);
        const auto& envelope=reply.as<Object>();
        if(envelope.size()!=1||!envelope.contains("incidents"))throw std::runtime_error("Invalid safety queue");
        const auto& rows=envelope.at("incidents").as<Array>();
        if(rows.size()>static_cast<std::size_t>(limit))throw std::runtime_error("Invalid safety queue size");
        Array incidents;std::set<std::string> seen;
        for(const auto& item:rows){
            const auto& row=item.as<Object>();
            if(row.size()!=4)throw std::runtime_error("Invalid safety queue row");
            const auto& id=row.at("id").as<std::string>();
            const auto& severity=row.at("severity").as<std::string>();
            const auto& state=row.at("state").as<std::string>();
            auto rev=row.at("revision").as<std::int64_t>();
            if(!canonical_reference(id)||!seen.insert(id).second||
               (severity!="routine"&&severity!="urgent"&&severity!="critical"))
                throw std::runtime_error("Invalid safety queue identity");
            std::string next;
            if(state=="reported"&&rev==0)next="triaged";
            else if(state=="triaged"&&rev==1)next=severity=="routine"?"escalated or resolved":"escalated";
            else if(state=="escalated"&&rev==2)next="resolved";
            else throw std::runtime_error("Invalid active safety state");
            Object out=row;out.emplace("next_steps",Json{std::move(next)});
            incidents.push_back(Json{std::move(out)});
        }
        std::string note="Review the exact incident reference and revision. Next steps describe the recorded lifecycle, not permission; the owning Staff service decides. ";
        note+=rows.size()==static_cast<std::size_t>(limit)?"Queue limit reached; other incidents may exist. ":"Queue returned within requested limit. ";
        note+="No external emergency dispatch is performed.";
        return Json{Object{{"incidents",Json{std::move(incidents)}},{"note",Json{std::move(note)}}}};
    }
    if(a.command=="incident-transition"){
        if(fields.size()!=3)throw std::invalid_argument("Invalid safety transition");
        const auto& id=fields.at("incident").as<std::string>();
        const auto& target=fields.at("target").as<std::string>();
        auto revision=fields.at("revision").as<std::int64_t>();
        if(!canonical_reference(id)||revision<0||revision>9007199254740991LL||
           (target!="triaged"&&target!="escalated"&&target!="resolved"))
            throw std::invalid_argument("Invalid exact safety transition");
        auto reply=console_.invoke(scope_,a.command,fields,p.staff);
        const auto& result=reply.as<Object>();
        if(result.size()!=1||!result.contains("state"))throw std::runtime_error("Invalid safety transition receipt");
        const auto& state=result.at("state").as<std::string>();
        if(state!=target&&state!="conflict"&&!(state=="escalation-required"&&target=="resolved"))
            throw std::runtime_error("Contradictory safety transition receipt");
        std::string note=state==target?"Owning transition recorded. ":"No new transition confirmed. ";
        note+="Refresh the restricted queue or read this exact incident before further action; no external dispatch.";
        return Json{Object{{"incident_reference",Json{id}},{"reviewed_revision",Json{revision}},{"requested_target",Json{target}},
                           {"state",Json{state}},{"note",Json{note}}}};
    }
    if(a.command=="logistics:equipment-checkout"||a.command=="logistics:equipment-return"){
        const bool checkout=a.command=="logistics:equipment-checkout";
        if(fields.size()!=(checkout?4u:1u))throw std::invalid_argument("Invalid equipment fields");
        const auto& loan=fields.at("loan").as<std::string>();
        if(!canonical_reference(loan))throw std::invalid_argument("Invalid equipment loan reference");
        Object receipt{{"loan_reference",Json{loan}}};
        if(checkout){
            const auto& item=fields.at("item").as<std::string>();
            const auto& member=fields.at("membership").as<std::string>();
            auto quantity=fields.at("amount").as<std::int64_t>();
            if(!canonical_reference(item)||!canonical_reference(member)||quantity<1||quantity>10000)
                throw std::invalid_argument("Invalid exact equipment checkout");
            receipt.emplace("item_reference",Json{item});
            receipt.emplace("membership_reference",Json{member});
            receipt.emplace("quantity",Json{quantity});
        }
        // The owning loan ID is durable. A transport failure or malformed
        // reply cannot distinguish a committed checkout from no checkout.
        // No automatic replay, replacement identity or optimistic stock update.
        std::string delivery="unknown",note="No owning equipment state confirmed. ";
        Json state{nullptr};
        try{
            auto route="/staff/v1/orgs/"+scope_.org+"/events/"+scope_.event+"/logistics/"+a.command.substr(10);
            auto reply=parse_json(logistics_.post(route,encode_json(Json{fields}),p.staff));
            const auto& result=reply.as<Object>();
            if(result.size()!=1||!result.contains("state"))throw std::runtime_error("Invalid equipment receipt");
            const auto& observed=result.at("state").as<std::string>();
            if(observed!="returned"&&!(checkout&&observed=="checked-out"))
                throw std::runtime_error("Invalid owning equipment state");
            state=Json{observed};delivery="responded";
            if(checkout&&observed=="returned")note="No new checkout; this exact loan was already returned. ";
            else if(checkout)note="Owning recorded checkout for this exact loan. ";
            else note="Owning recorded return for this exact loan. ";
        }catch(const std::exception&){
            delivery="unknown";state=Json{nullptr};note="No owning equipment state confirmed. ";
        }
        note+=checkout?"Preserve the exact loan, item, membership and quantity to reconcile; do not generate a replacement loan blindly.":"Preserve the exact loan reference for reconciliation; no return is inferred from failed delivery.";
        receipt.emplace("delivery",Json{delivery});
        receipt.emplace("owning_state",std::move(state));
        receipt.emplace("note",Json{note});
        return Json{std::move(receipt)};
    }
    if(a.command.starts_with("logistics:")){
        auto route="/staff/v1/orgs/"+scope_.org+"/events/"+scope_.event+"/logistics/"+a.command.substr(10);
        return parse_json(a.command=="logistics:dashboard"?logistics_.get(route,p.staff):logistics_.post(route,encode_json(Json{fields}),p.staff));
    }
    if(a.command=="privacy-queue")return console_.desk(scope_,"privacy-queue",scope_.event,{},fields.at("operation_id").as<std::string>(),p.staff,p.reg);
    if(a.command=="desk:checkin"){
        // The same scan ID identifies an owning admission; the transport
        // operation ID identifies delivery. Preserve both after any attempt.
        if(fields.size()!=3)throw std::invalid_argument("Invalid check-in fields");
        const auto& scan=fields.at("resource_id").as<std::string>();
        const auto& credential=fields.at("credential").as<std::string>();
        const auto& operation=fields.at("operation_id").as<std::string>();
        if(!canonical_reference(scan)||!canonical_reference(operation)||credential.empty()||credential.size()>2048)
            throw std::invalid_argument("Invalid exact check-in request");
        std::string delivery="unknown";Json state{nullptr};std::string note="No new admission confirmed. ";
        try{
            auto reply=console_.desk(scope_,"checkin",scan,{{"credential",Json{credential}}},operation,p.staff,p.reg);
            const auto& envelope=reply.as<Object>();
            auto observed=envelope.at("delivery").as<std::string>();
            if(observed=="responded"){
                if(envelope.size()!=2||!envelope.contains("result"))throw std::runtime_error("Invalid check-in receipt");
                const auto& row=envelope.at("result").as<Object>();
                if(row.size()!=1||!row.contains("status"))throw std::runtime_error("Invalid owning check-in result");
                auto status=row.at("status").as<std::string>();
                if(status!="confirmed"&&status!="already-confirmed"&&status!="invalid"&&status!="revoked-or-unknown"&&
                   status!="not-admissible"&&status!="conflict"&&status!="unavailable")
                    throw std::runtime_error("Invalid owning check-in status");
                state=Json{status};
                if(status=="confirmed")note="Owning recorded confirmation for this scan; not permission for another admission. ";
                else if(status=="already-confirmed")note="No new admission; this badge was previously confirmed. ";
            }else if(envelope.size()!=1||(observed!="pending"&&observed!="unknown"&&observed!="rejected"&&observed!="conflict"))
                throw std::runtime_error("Invalid check-in delivery");
            delivery=std::move(observed);
        }catch(const std::exception&){
            // A lost or unusable reply cannot tell us whether the owning
            // operation committed. No automatic resubmission or raw payload.
            delivery="unknown";state=Json{nullptr};note="No new admission confirmed. ";
        }
        note+="To reconcile a lost response, use the same scan and operation references and rescan the exact original badge. Do not generate replacement references blindly.";
        return Json{Object{{"scan_reference",Json{scan}},{"operation_reference",Json{operation}},{"delivery",Json{delivery}},
                           {"owning_state",std::move(state)},{"note",Json{note}}}};
    }
    if(a.command=="desk:refund-request"){
        // Existing TEST request only. Keep both the owning resource identity
        // and transport operation identity; repeating them cannot imply approval.
        if(fields.size()!=4)throw std::invalid_argument("Invalid refund request fields");
        const auto& resource=fields.at("resource_id").as<std::string>();
        const auto& payment=fields.at("payment_id").as<std::string>();
        const auto& operation=fields.at("operation_id").as<std::string>();
        auto amount=fields.at("amount_minor").as<std::int64_t>();
        if(!canonical_reference(resource)||!canonical_reference(payment)||!canonical_reference(operation)||amount<1||amount>9007199254740991LL)
            throw std::invalid_argument("Invalid exact refund request");
        auto reply=console_.desk(scope_,"refund-request",resource,{{"payment_id",Json{payment}},{"amount_minor",Json{amount}}},operation,p.staff,p.reg);
        const auto& envelope=reply.as<Object>();
        const auto& delivery=envelope.at("delivery").as<std::string>();
        Json state{nullptr};std::string note;
        if(delivery=="responded"){
            if(envelope.size()!=2||!envelope.contains("result"))throw std::runtime_error("Invalid refund receipt");
            const auto& row=envelope.at("result").as<Object>();
            if(row.size()!=1||!row.contains("status"))throw std::runtime_error("Invalid owning refund result");
            const auto& status=row.at("status").as<std::string>();
            if(status!="requested"&&status!="approved"&&status!="submitted"&&status!="settled"&&status!="conflict"&&status!="unavailable")
                throw std::runtime_error("Invalid owning refund status");
            state=Json{status};
            if(status=="conflict"||status=="unavailable")note="No new refund request confirmed. ";
            else if(status=="submitted")note="Settlement is not yet confirmed. ";
        }else{
            if(envelope.size()!=1||(delivery!="pending"&&delivery!="unknown"&&delivery!="rejected"&&delivery!="conflict"))
                throw std::runtime_error("Invalid refund delivery");
            note="No owning refund state confirmed. ";
        }
        note+="Recorded synthetic state, not authorization for a new refund or approval. Save the exact request, payment, submitted amount and operation reference; reuse them to reconcile a lost response.";
        return Json{Object{{"request_reference",Json{resource}},{"payment_reference",Json{payment}},{"operation_reference",Json{operation}},
                           {"submitted_amount_minor",Json{amount}},{"delivery",Json{delivery}},{"owning_state",std::move(state)},{"note",Json{note}}}};
    }
    if(a.command.starts_with("desk:")){
        auto body=fields;auto resource=body.at("resource_id").as<std::string>(),op=body.at("operation_id").as<std::string>();
        body.erase("resource_id");body.erase("operation_id");
        return console_.desk(scope_,a.command.substr(5),resource,body,op,p.staff,p.reg);
    }
    if(a.command=="panel-review"||a.command=="vendor-review"){
        if(fields.size()!=2)throw std::invalid_argument("Invalid review fields");
        const auto& ref=fields.at("application").as<std::string>();
        bool approve=fields.at("approve").as<bool>();
        if(!canonical_reference(ref))throw std::invalid_argument("Invalid review reference");
        const bool vendor=a.command=="vendor-review";
        auto reply=console_.invoke(scope_,a.command,fields,p.staff);
        const auto& result=reply.as<Object>();
        if(result.size()!=1||!result.contains("state"))throw std::runtime_error("Invalid owning review receipt");
        const auto& state=result.at("state").as<std::string>();
        if(state!="approved"&&state!="rejected"&&state!="unavailable"&&!(vendor&&state=="full"))
            throw std::runtime_error("Invalid owning review state");
        std::string note;
        if(state=="unavailable"||state=="full")note="No new decision confirmed. ";
        else if((state=="approved")!=approve)note="Recorded owning decision differs from requested decision. ";
        else note="Recorded owning decision. ";
        note+=(vendor?"Review is not payment or public booth confirmation. ":"Review is not a scheduled panel. ");
        note+="Refresh owning application list and compare this exact reference if a reply is lost.";
        return Json{Object{{"application_reference",Json{ref}},{"requested_approval",Json{approve}},{"state",Json{state}},{"note",Json{note}}}};
    }
    if(a.command=="panel-apply"||a.command=="vendor-apply"){
        // Keep exact application identity with the owning result. The
        // returned state is not a panel schedule, booth or payment receipt.
        const auto& reference=fields.at("application").as<std::string>();
        const bool panel=a.command=="panel-apply";
        if(!canonical_reference(reference)||(!panel&&!canonical_reference(fields.at("pool").as<std::string>())))throw std::invalid_argument("Invalid application reference");
        auto reply=console_.invoke(scope_,a.command,fields,p.staff,a.reg?p.reg:std::string_view{});
        const auto& result=reply.as<Object>();
        if(result.size()!=1||!result.contains("state"))throw std::runtime_error("Invalid owning application receipt");
        const auto& state=result.at("state").as<std::string>();
        if(state!="pending"&&state!="approved"&&state!="rejected"&&state!="conflict"&&state!="unavailable")throw std::runtime_error("Invalid owning application state");
        std::string note=panel?"Approval is not a scheduled panel.":"Approval is not a payment or booth confirmation.";
        if(state=="conflict"||state=="unavailable")note="No new submission confirmed. "+note;
        note+=" Save the reference and exact details; reuse them to reconcile a lost response.";
        return Json{Object{{"application_reference",Json{reference}},{"state",Json{state}},{"note",Json{note}}}};
    }
    return console_.invoke(scope_,a.command,fields,p.staff,a.reg?p.reg:std::string_view{});
}
}
