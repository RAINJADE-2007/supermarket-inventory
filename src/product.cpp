#include "inventory.h"

namespace 
{
bool isValidText(const std::string& text) 
{
    bool hasVisibleChar = false;
    for (char c : text)
    {
        if (c == '\t' || c == '\r' || c == '\n') 
        {
            return false;
        }
        if (c != ' ' && c != '\f' && c != '\v')
        {
            hasVisibleChar = true;
        }
    }
    return hasVisibleChar;
}

bool isValidList(const ProductList& list) 
{
    return list.size >= 0 && list.size <= MAX_PRODUCTS;
}

bool isValidPrice(long long priceFen)
{
    return priceFen >= 0 && priceFen <= MAX_PRICE_FEN;
}

bool isValidAmount(int amount)
{
    return amount >= 0 && amount <= MAX_STOCK;
}

} 

bool isValidProduct(const Product& product)
{
    return isValidText(product.id)
        && isValidText(product.name)
        && isValidText(product.category)
        && isValidPrice(product.priceFen)
        && isValidAmount(product.stock)
        && isValidAmount(product.warningStock);
}

Status findById(const ProductList& list, const std::string& id, int& index) 
{
    if (!isValidList(list) || !isValidText(id)) {
        return Status::InvalidInput;
    }

    for (int i = 0; i < list.size; ++i) 
    {
        if (list.data[i].id == id) {
            index = i;
            return Status::Ok;
        }
    }

    return Status::NotFound;
}

Status addProduct(ProductList& list, const Product& product) 
{
    if (!isValidList(list) || !isValidProduct(product))
    {
        return Status::InvalidInput;
    }

    int existing = 0;
    if (findById(list, product.id, existing) == Status::Ok)
    {
        return Status::DuplicateId;
    }

    if (list.size >= MAX_PRODUCTS)
    {
        return Status::CapacityExceeded;
    }

    list.data[list.size] = product;
    ++list.size;
    return Status::Ok;
}


Status updateProductInfo(ProductList& list, const std::string& id,
                         const std::string& name, const std::string& category,
                         long long priceFen, int warningStock) 
{
    if (!isValidText(name)
        || !isValidText(category)
        || !isValidPrice(priceFen)
        || !isValidAmount(warningStock))
    {
        return Status::InvalidInput;
    }

    int index = 0;
    Status status = findById(list, id, index);
    if (status != Status::Ok)
    {
        return status;
    }

    Product& target = list.data[index];
    target.name = name;
    target.category = category;
    target.priceFen = priceFen;
    target.warningStock = warningStock;
    return Status::Ok;
}
