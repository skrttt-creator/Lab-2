#pragma once

template <typename T>
class IIterator {
public:
    virtual ~IIterator() = default;

    
    virtual bool hasNext() const = 0;

    
    virtual void next() = 0;

    
    virtual const T& getCurrentItem() const = 0;

    
    virtual const T* tryGetCurrentItem() const = 0;

    
    virtual void reset() = 0;
};
