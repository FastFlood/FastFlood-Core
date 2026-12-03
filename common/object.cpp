#include "object.h"
#include "threading/eventdispatcher.h"

void Object::DispatchEventToApp(std::function<void(void)> backgroundTask, std::function<void(void)> completionTask, bool runCompletionOnMainThread)
{
    GetEventDispatcher()->DispatchEvent(backgroundTask,completionTask,runCompletionOnMainThread);
}


void Object::decRef(bool dealloc) const noexcept {
    --m_RefCount;
    if (m_RefCount == 0 && dealloc) {
        delete this;
    } else if (m_RefCount < 0) {
        FF_ERROR("Internal error: Object reference count < 0!\n");
        abort();
    }
}

Object::~Object()
{

}
