#pragma once

#include <stdexcept>
#include <string>

class CollectionException : public std::runtime_error {
public:
    explicit CollectionException(const std::string& message)
        : std::runtime_error(message) {}
};

using TreeException = CollectionException;

class KeyNotFoundException : public CollectionException {
public:
    explicit KeyNotFoundException(const std::string& message)
        : CollectionException(message) {}
};

class EmptyCollectionException : public CollectionException {
public:
    explicit EmptyCollectionException(const std::string& message)
        : CollectionException(message) {}
};

class InvalidArgumentException : public CollectionException {
public:
    explicit InvalidArgumentException(const std::string& message)
        : CollectionException(message) {}
};

class FormatParseException : public CollectionException {
public:
    explicit FormatParseException(const std::string& message)
        : CollectionException(message) {}
};

class InvalidOperationException : public CollectionException {
public:
    explicit InvalidOperationException(const std::string& message)
        : CollectionException(message) {}
};

class NullPointerException : public CollectionException {
public:
    explicit NullPointerException(const std::string& message)
        : CollectionException(message) {}
};

class IndexOutOfRangeException : public CollectionException {
public:
    explicit IndexOutOfRangeException(const std::string& message)
        : CollectionException(message) {}
};

class DimensionMismatchException : public CollectionException {
public:
    explicit DimensionMismatchException(const std::string& message)
        : CollectionException(message) {}
};
